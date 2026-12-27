//
//  WbsPatcher.cpp
//  IntelWBSBridge
//
//  Minimal C++ port of Dino-VN/MtkWireless bluetoothd WBS/HFP page patches,
//  APFS sealed-volume verifyOp restore hook, and IOUSBHostFamily ISOC mSBC
//  bridge scoped strictly to Intel AX101 (8087:0026).
//

#include "WbsPatcher.hpp"

#include <Headers/kern_api.hpp>
#include <Headers/kern_util.hpp>
#include <IOKit/IOLocks.h>
#include <IOKit/IOService.h>
#include <IOKit/usb/IOUSBHostDevice.h>
#include <IOKit/usb/IOUSBHostInterface.h>
#include <IOKit/usb/IOUSBHostPipe.h>
#include <kern/thread_call.h>
#include <libkern/c++/OSBoolean.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSNumber.h>
#include <sys/errno.h>
#include <sys/sysctl.h>
#include <sys/syslimits.h>
#include <sys/vnode.h>

#include "msbc/UsbMsbcBridge.hpp"
#include "msbc/UsbMsbcScope.hpp"

#define DRV_NAME "intelwbs"

namespace {

// ---------------------------------------------------------------------------
// State & diagnostics
// ---------------------------------------------------------------------------
mach_vm_address_t orgIsoIo {};
mach_vm_address_t orgSelectAlternateSetting {};
mach_vm_address_t orgInterfaceClose {};
mach_vm_address_t orgGetPipeProperties {};
mach_vm_address_t orgCopyPipe {};
mach_vm_address_t orgCsValidatePage {};

UsbMsbcBridge *msbcBridge {};
bool msbcReady {};
bool msbcPatchEnabled {};
bool anyBuildPatches {};
bool verifyFixEnabled {};
bool verifyFixRouted {};
bool csValidateRouted {};

volatile SInt32 bluetoothdBuild {};
char bluetoothdBuildName[16] {};
volatile SInt32 bluetoothdPages {};
volatile SInt32 bluetoothdPagesUnpatched {};
volatile SInt32 bluetoothdWbsPatched {};
volatile SInt32 bluetoothdHfpFillPatched {};
volatile SInt32 bluetoothdSitesAmbiguous {};
volatile SInt32 verifyOpState {};
volatile SInt32 verifyRestored {};
volatile SInt32 verifyRestoreFailed {};
volatile SInt32 verifyFailed {};
volatile uint64_t verifyLastFailOffset {};
volatile SInt32 patchRangeOverflow {};
volatile SInt32 alt6Mapped {};
volatile SInt32 alt6MapFailed {};
volatile SInt32 alt6Fallback {};
volatile SInt32 scoPipesObserved {};
volatile uint32_t lastAlt6Status {};
volatile uint32_t lastScoEpAddr {};
volatile uint32_t lastScoMaxPacket {};
volatile uint32_t lastScoInterval {};
volatile uint32_t lastScoAlt {};

bool msbcSenderNative {};
uint8_t msbcFeatureLatch {}; // 0 undecided, 1 on, 2 off

enum BluetoothdBuild : SInt32 {
    BuildUnread = 0, BuildOther = 1, Build25G241 = 2, Build25G332 = 3, Build25G342 = 4, BuildLater = 5
};

enum VerifyOpState : SInt32 {
    VerifyOpInstalled = 1,
    VerifyOpNoSymbols = 2,
    VerifyOpBadIndex = 3,
    VerifyOpBadVnode = 4,
    VerifyOpNoEntry = 5,
    VerifyOpNoWrite = 6,
};

struct PageSite {
    const uint8_t *find;
    const uint8_t *findMask;
    const uint8_t *replace;
    const uint8_t *replaceMask;
    size_t length;
};

struct PatchRange {
    uint64_t fileOffset;
    uint32_t length;
    uint8_t original[64];
    uint8_t patched[64];
};

static constexpr uint32_t kPatchRanges = 64;
static constexpr uint32_t kMaxRangeLen = 64;
static constexpr uint32_t kPageRangeHeadroom = 4;
static constexpr size_t kVerifyCopySize = 16384;

PatchRange patchRanges[kPatchRanges] {};
uint32_t patchRangeCount {};

IOLock *pageLock {};
uint8_t *pageSnapshot {};
IOLock *verifyCopyLock {};
uint8_t *verifyCopy {};
vnode_t bluetoothdVnode {};
thread_call_t publishCall {};

mach_vm_address_t vnopVerifyDesc {};
uint32_t vnodeOpsOffset {};

using VnodeOp = int (*)(void *);
VnodeOp orgVerifyOp {};

struct VnopVerifyArgs {
    void *a_desc;
    vnode_t a_vp;
    off_t a_foffset;
    uint8_t *a_buf;
    size_t a_bufsize;
    size_t *a_verifyblksize;
    void **a_verifyctxp;
    uint32_t a_flags;
    vfs_context_t a_context;
    void *a_verifykind;
};

inline bool isMsbcReady() {
    return __atomic_load_n(&msbcReady, __ATOMIC_ACQUIRE);
}

void publishCounters() {
    IOService *res = IOService::getResourceService();
    OSDictionary *d = OSDictionary::withCapacity(24);
    if (!res || !d) {
        OSSafeReleaseNULL(d);
        return;
    }
    auto num = [d](const char *key, uint32_t value) {
        if (OSNumber *n = OSNumber::withNumber(value, 32)) {
            d->setObject(key, n);
            n->release();
        }
    };
    num("MsbcBridgeReady", isMsbcReady() ? 1 : 0);
    num("CsValidateRouted", csValidateRouted ? 1 : 0);
    num("BluetoothdPages", (uint32_t)bluetoothdPages);
    num("BluetoothdPagesUnpatched", (uint32_t)bluetoothdPagesUnpatched);
    num("BluetoothdWbsPatched", (uint32_t)bluetoothdWbsPatched);
    num("BluetoothdHfpFillPatched", (uint32_t)bluetoothdHfpFillPatched);
    num("BluetoothdSitesAmbiguous", (uint32_t)bluetoothdSitesAmbiguous);
    num("BluetoothdVerifyHookState", (uint32_t)__atomic_load_n(&verifyOpState, __ATOMIC_ACQUIRE));
    num("VerifyRestored", (uint32_t)verifyRestored);
    num("VerifyRestoreFailed", (uint32_t)verifyRestoreFailed);
    num("VerifyFailed", (uint32_t)verifyFailed);
    num("PatchRangeCount", __atomic_load_n(&patchRangeCount, __ATOMIC_ACQUIRE));
    num("PatchRangeOverflow", (uint32_t)patchRangeOverflow);
    num("Alt6Mapped", (uint32_t)alt6Mapped);
    num("Alt6MapFailed", (uint32_t)alt6MapFailed);
    num("Alt6Fallback", (uint32_t)alt6Fallback);
    num("LastAlt6Status", lastAlt6Status);
    num("ScoPipesObserved", (uint32_t)scoPipesObserved);
    num("LastScoEpAddr", lastScoEpAddr);
    num("LastScoMaxPacket", lastScoMaxPacket);
    num("LastScoInterval", lastScoInterval);
    num("LastScoAlt", lastScoAlt);
    res->setProperty("IntelWBSBridge", d);
    d->release();
}

void publishDeferred(thread_call_param_t, thread_call_param_t) {
    publishCounters();
}

void publishLater() {
    if (publishCall)
        thread_call_enter(publishCall);
}

// ---------------------------------------------------------------------------
// Tahoe build check (25G241+)
// ---------------------------------------------------------------------------
bool tahoeBuildSince(const char *build, uint32_t minMinor) {
    if (!build || build[0] != '2' || build[1] != '5')
        return false;
    const char letter = build[2];
    if (letter < 'G' || letter > 'Z')
        return false;
    if (letter > 'G')
        return true;
    uint32_t num = 0;
    size_t i = 3;
    if (build[i] < '0' || build[i] > '9')
        return false;
    while (build[i] >= '0' && build[i] <= '9') {
        num = num * 10 + (uint32_t)(build[i] - '0');
        if (num > 999999)
            return false;
        i++;
    }
    return num >= minMinor;
}

SInt32 readBluetoothdBuild() {
    SInt32 state = __atomic_load_n(&bluetoothdBuild, __ATOMIC_ACQUIRE);
    if (state != BuildUnread)
        return state;
    char build[sizeof(bluetoothdBuildName)] {};
    size_t size = sizeof(build) - 1;
    if (sysctlbyname("kern.osversion", build, &size, nullptr, 0) != 0 || build[0] == 0)
        return BuildUnread;
    if (strcmp(build, "25G342") == 0)
        state = Build25G342;
    else if (strcmp(build, "25G332") == 0)
        state = Build25G332;
    else if (strcmp(build, "25G241") == 0)
        state = Build25G241;
    else
        state = tahoeBuildSince(build, 241) ? BuildLater : BuildOther;
    memcpy(bluetoothdBuildName, build, sizeof(build));
    __atomic_store_n(&bluetoothdBuild, state, __ATOMIC_RELEASE);
    return state;
}

// ---------------------------------------------------------------------------
// Page patch signatures (verified unique hits on 25G342 /usr/sbin/bluetoothd)
//   wbsFind     @ 0x378738
//   hfpFillFind @ 0x33b505
// ---------------------------------------------------------------------------
const uint8_t wbsFind[] {
    0x55, 0x48, 0x89, 0xe5, 0xe8, 0x31, 0xfd, 0x01, 0x00, 0x8b, 0x88, 0x34, 0x03, 0x00, 0x00, 0x8d,
    0x41, 0xff, 0x3d, 0xce, 0x07, 0x00, 0x00, 0x77, 0x10, 0xb0, 0x01, 0x83, 0xf9, 0x0a, 0x73, 0x28,
    0xb8, 0xf3, 0x01, 0x00, 0x00, 0xd3, 0xe8, 0xeb, 0x1f, 0x8d, 0x91, 0x30, 0xf8, 0xff, 0xff, 0xb0,
    0x01, 0x81, 0xfa, 0xd0, 0x07, 0x00, 0x00, 0x72, 0x0f, 0x81, 0xc1, 0x60, 0xf0, 0xff, 0xff, 0x81,
    0xf9, 0xd0, 0x07, 0x00, 0x00, 0x0f, 0x92, 0xc0, 0x24, 0x01, 0x5d, 0xc3
};
const uint8_t wbsReplace[] {
    0x55, 0x48, 0x89, 0xe5, 0xe8, 0x31, 0xfd, 0x01, 0x00, 0x8b, 0x88, 0x34, 0x03, 0x00, 0x00, 0x8d,
    0x41, 0x00, 0x3d, 0xcf, 0x07, 0x00, 0x00, 0x77, 0x10, 0xb0, 0x01, 0x83, 0xf9, 0x0a, 0x73, 0x28,
    0xb8, 0xf3, 0x01, 0x00, 0x00, 0xd3, 0xe8, 0xeb, 0x1f, 0x8d, 0x91, 0x30, 0xf8, 0xff, 0xff, 0xb0,
    0x01, 0x81, 0xfa, 0xd0, 0x07, 0x00, 0x00, 0x72, 0x0f, 0x81, 0xc1, 0x60, 0xf0, 0xff, 0xff, 0x81,
    0xf9, 0xd0, 0x07, 0x00, 0x00, 0x0f, 0x92, 0xc0, 0x24, 0x01, 0x5d, 0xc3
};
const uint8_t wbsFindMask[] {
    0xff, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff
};
const uint8_t wbsReplaceMask[] {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0xff, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

const uint8_t hfpFillFind[] {
    0x48, 0x0f, 0xaf, 0xd0, 0x4c, 0x89, 0xf6, 0xe8, 0x33, 0x2f, 0xfd, 0xff, 0x48, 0x85, 0xc0, 0x0f,
    0x84, 0x83, 0x00, 0x00, 0x00, 0x49, 0x89, 0xc4, 0x48, 0x89, 0x83, 0xd0, 0x00, 0x00, 0x00
};
const uint8_t hfpFillFindMask[] {
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff,
    0xff, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff
};
const uint8_t hfpFillReplace[] {
    0x0f, 0x1f, 0x40, 0x00, 0x4c, 0x89, 0xf6, 0xe8, 0x33, 0x2f, 0xfd, 0xff, 0x48, 0x85, 0xc0, 0x0f,
    0x84, 0x83, 0x00, 0x00, 0x00, 0x49, 0x89, 0xc4, 0x48, 0x89, 0x83, 0xd0, 0x00, 0x00, 0x00
};
const uint8_t hfpFillReplaceMask[] {
    0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

int32_t findSiteInPage(const uint8_t *page, size_t pageSize, const PageSite &s) {
    if (!page || s.length == 0 || s.length > pageSize)
        return -1;
    int32_t found = -1;
    const size_t limit = pageSize - s.length;
    for (size_t off = 0; off <= limit; off++) {
        bool ok = true;
        for (size_t i = 0; i < s.length; i++) {
            if (s.findMask[i] && page[off + i] != s.find[i]) {
                ok = false;
                break;
            }
        }
        if (ok) {
            if (found >= 0)
                return -2; // ambiguous
            found = (int32_t)off;
        }
    }
    return found;
}

bool applySiteAt(uint8_t *page, size_t pageSize, size_t off, const PageSite &s) {
    if (!page || off + s.length > pageSize)
        return false;
    for (size_t i = 0; i < s.length; i++) {
        if (s.replaceMask[i])
            page[off + i] = s.replace[i];
    }
    return true;
}

// ---------------------------------------------------------------------------
// APFS verify block restore hook (prevents apfs_announce_hash_mismatch SIGBUS)
// ---------------------------------------------------------------------------
void *const *vnodeOpsFields(vnode_t vp) {
    return reinterpret_cast<void *const *>(reinterpret_cast<const uint8_t *>(vp) + vnodeOpsOffset);
}

uint32_t decodeVnodeOpsOffset(const uint8_t *code, size_t size, uint64_t codeAddress, uint64_t desc) {
    for (size_t i = 4; i + 7 <= size; i++) {
        if ((code[i] & 0xfb) != 0x48 || code[i + 1] != 0x63 || (code[i + 2] & 0xc7) != 0x05)
            continue;
        int32_t rel;
        memcpy(&rel, code + i + 3, sizeof(rel));
        if (codeAddress + i + 7 + (uint64_t)(int64_t)rel != desc)
            continue;
        // preceding instruction: movq disp32(%reg), %reg  (48/49 8b 80..bf disp32)
        if (i >= 7 && (code[i - 7] == 0x48 || code[i - 7] == 0x49) && code[i - 6] == 0x8b &&
            (code[i - 5] & 0xc0) == 0x80) {
            uint32_t off;
            memcpy(&off, code + i - 4, sizeof(off));
            return off;
        }
    }
    return 0;
}

void recordPageDiff(memory_object_offset_t pageOffset, const uint8_t *orig, const uint8_t *curr) {
    size_t i = 0;
    while (i < PAGE_SIZE) {
        if (orig[i] == curr[i]) {
            i++;
            continue;
        }
        size_t start = i;
        while (i < PAGE_SIZE && i - start < kMaxRangeLen && orig[i] != curr[i])
            i++;
        uint32_t idx = __atomic_load_n(&patchRangeCount, __ATOMIC_RELAXED);
        if (idx >= kPatchRanges) {
            OSIncrementAtomic(&patchRangeOverflow);
            return;
        }
        PatchRange &r = patchRanges[idx];
        r.fileOffset = (uint64_t)pageOffset + start;
        r.length = (uint32_t)(i - start);
        memcpy(r.original, orig + start, r.length);
        memcpy(r.patched, curr + start, r.length);
        __atomic_store_n(&patchRangeCount, idx + 1, __ATOMIC_RELEASE);
    }
}

void restorePatchedPageLocked(memory_object_offset_t pageOffset, const void *data) {
    if (!data)
        return;
    uint8_t *page = const_cast<uint8_t *>(reinterpret_cast<const uint8_t *>(data));
    const uint64_t base = (uint64_t)pageOffset;
    const uint32_t count = __atomic_load_n(&patchRangeCount, __ATOMIC_ACQUIRE);
    for (uint32_t i = 0; i < count; i++) {
        const PatchRange &r = patchRanges[i];
        if (r.fileOffset < base || r.fileOffset - base + r.length > PAGE_SIZE)
            continue;
        uint8_t *dst = page + (r.fileOffset - base);
        if (memcmp(dst, r.patched, r.length) == 0)
            memcpy(dst, r.original, r.length);
    }
}

static __attribute__((noinline)) bool isBluetoothdPath(vnode_t vp) {
    static constexpr char bluetoothd[] = "/usr/sbin/bluetoothd";
    char path[PATH_MAX];
    int pathLength = PATH_MAX;
    return vn_getpath(vp, path, &pathLength) == 0 && UNLIKELY(strcmp(path, bluetoothd) == 0);
}

bool isBluetoothd(vnode_t vp) {
    if (!vp)
        return false;
    const char *name = vnode_getname(vp);
    if (name) {
        bool maybe = strcmp(name, "bluetoothd") == 0;
        vnode_putname(name);
        if (LIKELY(!maybe))
            return false;
    }
    return isBluetoothdPath(vp);
}

template <typename Verify>
errno_t verifyBluetoothdBlock(vnode_t vp, off_t offset, uint8_t *buf, size_t size, uint32_t flags, Verify &&verify) {
    if (LIKELY(!buf) || !size || !pageLock || flags != 0 || offset < 0)
        return verify(buf);
    vnode_t known = __atomic_load_n(&bluetoothdVnode, __ATOMIC_ACQUIRE);
    if (LIKELY(known ? vp != known : !isBluetoothd(vp)))
        return verify(buf);
    IOLockLock(pageLock);
    const uint64_t start = (uint64_t)offset;
    const uint32_t count = __atomic_load_n(&patchRangeCount, __ATOMIC_ACQUIRE);
    auto patchedInBlock = [&](const PatchRange &r) {
        return r.fileOffset >= start && r.fileOffset - start <= size && r.length <= size - (r.fileOffset - start) &&
               memcmp(buf + (r.fileOffset - start), r.patched, r.length) == 0;
    };
    bool restore = false;
    for (uint32_t i = 0; i < count && !restore; i++)
        restore = patchedInBlock(patchRanges[i]);
    if (!restore) {
        errno_t err = verify(buf);
        IOLockUnlock(pageLock);
        if (err) {
            OSIncrementAtomic(&verifyFailed);
            __atomic_store_n(&verifyLastFailOffset, (uint64_t)offset, __ATOMIC_RELAXED);
            publishLater();
        }
        return err;
    }
    const bool pooled = verifyCopy && size <= kVerifyCopySize && IOLockTryLock(verifyCopyLock);
    auto copy = pooled ? verifyCopy : static_cast<uint8_t *>(IOMalloc(size));
    if (!copy) {
        OSIncrementAtomic(&verifyRestoreFailed);
        errno_t err = verify(buf);
        IOLockUnlock(pageLock);
        publishLater();
        return err;
    }
    memcpy(copy, buf, size);
    for (uint32_t i = 0; i < count; i++) {
        const PatchRange &r = patchRanges[i];
        if (patchedInBlock(r))
            memcpy(copy + (r.fileOffset - start), r.original, r.length);
    }
    IOLockUnlock(pageLock);
    errno_t err = verify(copy);
    if (pooled)
        IOLockUnlock(verifyCopyLock);
    else
        IOFree(copy, size);
    OSIncrementAtomic(err ? &verifyRestoreFailed : &verifyRestored);
    publishLater();
    return err;
}

int verifyOp(void *arg) {
    auto *ap = static_cast<VnopVerifyArgs *>(arg);
    const VnodeOp org = __atomic_load_n(&orgVerifyOp, __ATOMIC_ACQUIRE);
    return verifyBluetoothdBlock(ap->a_vp, ap->a_foffset, ap->a_buf, ap->a_bufsize, ap->a_flags,
                                 [ap, org](uint8_t *buf) {
        if (buf == ap->a_buf)
            return org(ap);
        uint8_t *const shared = ap->a_buf;
        ap->a_buf = buf;
        const int err = org(ap);
        ap->a_buf = shared;
        return err;
    });
}

void installVerifyOp(vnode_t vp) {
    SInt32 state = VerifyOpNoSymbols;
    if (vnopVerifyDesc && vnodeOpsOffset) {
        const int index = *reinterpret_cast<const volatile int *>(vnopVerifyDesc);
        void *const *fields = vnodeOpsFields(vp);
        if (index <= 0 || index >= 1024) {
            state = VerifyOpBadIndex;
        } else if (!fields[0] || fields[1] != static_cast<void *>(vnode_mount(vp)) || fields[2] != vnode_fsnode(vp)) {
            state = VerifyOpBadVnode;
        } else {
            VnodeOp *slot = static_cast<VnodeOp *>(fields[0]) + index;
            const VnodeOp current = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
            if (!current) {
                state = VerifyOpNoEntry;
            } else {
                __atomic_store_n(&orgVerifyOp, current, __ATOMIC_RELEASE);
                const bool writable = MachInfo::setKernelWriting(true, KernelPatcher::kernelWriteLock) == KERN_SUCCESS;
                if (writable) {
                    __atomic_store_n(slot, &verifyOp, __ATOMIC_RELEASE);
                    MachInfo::setKernelWriting(false, KernelPatcher::kernelWriteLock);
                }
                state = writable ? VerifyOpInstalled : VerifyOpNoWrite;
            }
        }
    }
    verifyFixRouted = (state == VerifyOpInstalled);
    __atomic_store_n(&verifyOpState, state, __ATOMIC_RELEASE);
    SYSLOG(DRV_NAME, "bluetoothd verify-block fix state %d (v_op at 0x%x)", (int)state, vnodeOpsOffset);
}

bool patchBluetoothdPage(void *data) {
    if (!msbcPatchEnabled || !isMsbcReady())
        return false;
    const SInt32 build = readBluetoothdBuild();
    if (build == BuildUnread)
        return false;
    if (build == BuildOther && !anyBuildPatches)
        return false;
    if (msbcFeatureLatch == 2)
        return false;

    uint8_t *page = static_cast<uint8_t *>(data);
    bool patched = false;

    struct NamedSite {
        const char *name;
        PageSite site;
        volatile SInt32 *counter;
    };
    const NamedSite sites[] {
        {"HFP complete PCM chunks", {hfpFillFind, hfpFillFindMask, hfpFillReplace, hfpFillReplaceMask, sizeof(hfpFillFind)}, &bluetoothdHfpFillPatched},
        {"HFP wideband gate", {wbsFind, wbsFindMask, wbsReplace, wbsReplaceMask, sizeof(wbsFind)}, &bluetoothdWbsPatched},
    };

    for (const NamedSite &s : sites) {
        const int32_t at = findSiteInPage(page, PAGE_SIZE, s.site);
        if (at == -1)
            continue;
        if (at == -2) {
            if (msbcFeatureLatch == 0)
                msbcFeatureLatch = 2;
            OSIncrementAtomic(&bluetoothdSitesAmbiguous);
            SYSLOG(DRV_NAME, "bluetoothd %s: ambiguous, left native", s.name);
            continue;
        }
        if (s.counter == &bluetoothdHfpFillPatched)
            msbcSenderNative = true;
        if (s.counter == &bluetoothdWbsPatched && msbcSenderNative)
            continue;
        if (msbcFeatureLatch == 0)
            msbcFeatureLatch = 1;
        if (!applySiteAt(page, PAGE_SIZE, (size_t)at, s.site))
            continue;
        if (s.counter == &bluetoothdHfpFillPatched)
            msbcSenderNative = false;
        OSIncrementAtomic(s.counter);
        SYSLOG(DRV_NAME, "patched bluetoothd %s (page offset 0x%x)", s.name, (unsigned)at);
        patched = true;
    }
    return patched;
}

void csValidatePage(vnode_t vp, memory_object_t pager, memory_object_offset_t pageOffset,
                    const void *data, int *validated, int *tainted, int *nx) {
    auto org = FunctionCast(csValidatePage, orgCsValidatePage);
    if (LIKELY(!isBluetoothd(vp))) {
        org(vp, pager, pageOffset, data, validated, tainted, nx);
        return;
    }
    OSIncrementAtomic(&bluetoothdPages);
    if (verifyFixEnabled && pageLock && pageSnapshot && UNLIKELY(!__atomic_load_n(&verifyOpState, __ATOMIC_ACQUIRE))) {
        IOLockLock(pageLock);
        if (!verifyOpState)
            installVerifyOp(vp);
        IOLockUnlock(pageLock);
        publishLater();
    }
    // Fail closed: without APFS verifyOp restore, never patch bluetoothd pages.
    if (!verifyFixRouted) {
        org(vp, pager, pageOffset, data, validated, tainted, nx);
        OSIncrementAtomic(&bluetoothdPagesUnpatched);
        return;
    }
    IOLockLock(pageLock);
    if (__atomic_load_n(&bluetoothdVnode, __ATOMIC_RELAXED) != vp) {
        msbcFeatureLatch = 0;
        msbcSenderNative = false;
    }
    __atomic_store_n(&bluetoothdVnode, vp, __ATOMIC_RELEASE);
    restorePatchedPageLocked(pageOffset, data);
    memcpy(pageSnapshot, data, PAGE_SIZE);
    org(vp, pager, pageOffset, data, validated, tainted, nx);
    bool patched = false;
    if (__atomic_load_n(&patchRangeCount, __ATOMIC_RELAXED) + kPageRangeHeadroom <= kPatchRanges)
        patched = patchBluetoothdPage(const_cast<void *>(data));
    else
        OSIncrementAtomic(&bluetoothdPagesUnpatched);
    if (memcmp(pageSnapshot, data, PAGE_SIZE) != 0)
        recordPageDiff(pageOffset, pageSnapshot, static_cast<const uint8_t *>(data));
    IOLockUnlock(pageLock);
    if (patched)
        publishLater();
}

// ---------------------------------------------------------------------------
// IOUSBHostFamily routes (scoped strictly to Intel AX101 8087:0026)
// ---------------------------------------------------------------------------
IOReturn isoIo(IOUSBHostPipe *pipe, IOMemoryDescriptor *data, IOUSBHostIsochronousFrame *frames,
               uint32_t count, uint64_t firstFrame, IOUSBHostIsochronousCompletion *completion) {
    auto original = reinterpret_cast<UsbMsbcBridge::IsoIo>(orgIsoIo);
    if (isMsbcReady() && msbcBridge && msbcBridge->handlesPipe(pipe))
        return msbcBridge->io(pipe, data, frames, count, firstFrame, completion, original);
    return original(pipe, data, frames, count, firstFrame, completion);
}

IOReturn selectAlternateSetting(IOUSBHostInterface *interface, uint8_t alternate) {
    auto original = FunctionCast(selectAlternateSetting, orgSelectAlternateSetting);
    const bool cached = isMsbcReady() && msbcBridge && msbcCachedScoInterface(interface);
    const bool scoped = cached || (isMsbcReady() && msbcBridge && msbcBridge->ownsInterface(interface));
    const bool mapped = cached && alternate == 4;
    const uint64_t generation = scoped ? msbcBridge->beginInterfaceChange() : 0;

    IOReturn result = original(interface, mapped ? 6 : alternate);
    if (mapped) {
        if (result == kIOReturnSuccess) {
            OSIncrementAtomic(&alt6Mapped);
            msbcBridge->detach(generation);
            if (!msbcBridge->bindPhysicalInterface(interface, generation)) {
                OSIncrementAtomic(&alt6MapFailed);
                return kIOReturnAborted;
            }
            publishLater();
            return result;
        }
        // Safe fallback to native alt setting 4 (8 kHz CVSD) if Intel AX101 rejects alt 6.
        OSIncrementAtomic(&alt6MapFailed);
        __atomic_store_n(&lastAlt6Status, (uint32_t)result, __ATOMIC_RELEASE);
        IOReturn fb = original(interface, alternate);
        if (fb == kIOReturnSuccess)
            OSIncrementAtomic(&alt6Fallback);
        msbcBridge->detach(generation);
        publishLater();
        return fb;
    }

    if (scoped && result == kIOReturnSuccess) {
        msbcBridge->detach(generation);
    }
    return result;
}

void interfaceClose(IOUSBHostInterface *interface, IOService *client, IOOptionBits options) {
    const bool closing = interface && client && interface->isOpen(client);
    const bool scoped = closing && isMsbcReady() && msbcBridge &&
        (msbcBridge->ownsInterface(interface) || msbcCachedScoInterface(interface));
    const uint64_t generation = scoped ? msbcBridge->beginInterfaceChange() : 0;
    FunctionCast(interfaceClose, orgInterfaceClose)(interface, client, options);
    if (scoped)
        msbcBridge->detach(generation);
}

IOReturn getPipeProperties(IOService *client, uint8_t pipeRef, uint64_t *direction,
                           uint64_t *number, uint64_t *type, uint64_t *maxPacket, uint64_t *interval) {
    IOReturn result = FunctionCast(getPipeProperties, orgGetPipeProperties)(client, pipeRef, direction,
        number, type, maxPacket, interval);
    if (result != kIOReturnSuccess || !isMsbcReady() || !msbcBridge || !client)
        return result;
    auto *interface = OSDynamicCast(IOUSBHostInterface, client->getProvider());
    if (msbcCachedScoInterface(interface) && msbcBridge->mapsPhysicalInterface(interface) &&
        direction && number && type && maxPacket && interval && *direction <= 1 &&
        *number == 3 && *type == 1 && *maxPacket >= MtkMsbcStream::kWirePacket &&
        (*interval == 1 || *interval == 4))
        *maxPacket = 33;
    return result;
}

IOUSBHostPipe *copyPipe(IOUSBHostInterface *interface, uint8_t address) {
    IOUSBHostPipe *pipe = FunctionCast(copyPipe, orgCopyPipe)(interface, address);
    if (!pipe)
        return pipe;
    if ((address == 0x03 || address == 0x83) && isMsbcReady() && msbcBridge) {
        if (msbcCachedScoInterface(interface)) {
            const auto *id = interface->getInterfaceDescriptor();
            const auto *ep = pipe->getEndpointDescriptor();
            if (id) __atomic_store_n(&lastScoAlt, (uint32_t)id->bAlternateSetting, __ATOMIC_RELEASE);
            if (ep) {
                __atomic_store_n(&lastScoEpAddr, (uint32_t)ep->bEndpointAddress, __ATOMIC_RELEASE);
                __atomic_store_n(&lastScoMaxPacket, (uint32_t)OSSwapLittleToHostInt16(ep->wMaxPacketSize), __ATOMIC_RELEASE);
                __atomic_store_n(&lastScoInterval, (uint32_t)ep->bInterval, __ATOMIC_RELEASE);
            }
            publishLater();
        }
        if (msbcBridge->observePipe(interface, pipe)) {
            OSIncrementAtomic(&scoPipesObserved);
            msbcBridge->publishStatus();
            publishLater();
        }
    }
    return pipe;
}

const char *pathIOUSBHostFamily[] {
    "/System/Library/Extensions/IOUSBHostFamily.kext/Contents/MacOS/IOUSBHostFamily"
};
KernelPatcher::KextInfo kextIOUSBHostFamily {
    "com.apple.iokit.IOUSBHostFamily", pathIOUSBHostFamily, 1,
    {true, true}, {}, KernelPatcher::KextInfo::Unloaded
};

void processKext(void *, KernelPatcher &patcher, size_t index, mach_vm_address_t address, size_t size) {
    if (index != kextIOUSBHostFamily.loadIndex)
        return;

    KernelPatcher::RouteRequest routes[] {
        {"__ZN18IOUSBHostInterface8copyPipeEh",
         reinterpret_cast<void *>(copyPipe), orgCopyPipe},
        {"__ZN18IOUSBHostInterface5closeEP9IOServicej",
         reinterpret_cast<void *>(interfaceClose), orgInterfaceClose},
        {"__ZN13IOUSBHostPipe2ioEP18IOMemoryDescriptorP25IOUSBHostIsochronousFramejyP30IOUSBHostIsochronousCompletion",
         reinterpret_cast<void *>(isoIo), orgIsoIo},
        {"__ZN18IOUSBHostInterface22selectAlternateSettingEh",
         reinterpret_cast<void *>(selectAlternateSetting), orgSelectAlternateSetting},
        {"__ZN31AppleUSBHostInterfaceUserClient17GetPipePropertiesEhPyS0_S0_S0_S0_",
         reinterpret_cast<void *>(getPipeProperties), orgGetPipeProperties},
    };

    for (auto &request : routes) {
        request.from = patcher.solveSymbol(index, request.symbol, address, size);
        if (!request.from || patcher.getError() != KernelPatcher::Error::NoError) {
            SYSLOG(DRV_NAME, "IOUSBHostFamily symbol unavailable: %s", request.symbol);
            patcher.clearError();
            return;
        }
    }

    auto *bridge = UsbMsbcBridge::create();
    if (!bridge) {
        SYSLOG(DRV_NAME, "UsbMsbcBridge allocation failed");
        return;
    }
    msbcBridge = bridge;

    const bool routed = patcher.routeMultiple(index, routes, arrsize(routes), address, size);
    if (!routed || patcher.getError() != KernelPatcher::Error::NoError ||
        !orgCopyPipe || !orgInterfaceClose || !orgIsoIo || !orgSelectAlternateSetting || !orgGetPipeProperties) {
        SYSLOG(DRV_NAME, "IOUSBHostFamily routes incomplete; WBS bridge disabled");
        patcher.clearError();
        msbcBridge = nullptr;
        bridge->release();
        return;
    }

    __atomic_store_n(&msbcReady, true, __ATOMIC_RELEASE);
    bridge->publishStatus();
    publishCounters();
    SYSLOG(DRV_NAME, "Intel AX101 (8087:0026) USB mSBC bridge ready");
}

void processPatcher(void *, KernelPatcher &patcher) {
    if (verifyFixEnabled && pageLock && pageSnapshot) {
        vnopVerifyDesc = patcher.solveSymbol(KernelPatcher::KernelID, "_vnop_verify_desc");
        const mach_vm_address_t kpi = patcher.solveSymbol(KernelPatcher::KernelID, "_VNOP_VERIFY");
        if (!vnopVerifyDesc || !kpi)
            patcher.clearError();
        else
            vnodeOpsOffset = decodeVnodeOpsOffset(reinterpret_cast<const uint8_t *>(kpi), 192, kpi, vnopVerifyDesc);
        SYSLOG(DRV_NAME, "bluetoothd verify-block fix: v_op at 0x%x", vnodeOpsOffset);
    }
    KernelPatcher::RouteRequest route {"_cs_validate_page", reinterpret_cast<void *>(csValidatePage), orgCsValidatePage};
    csValidateRouted = patcher.routeMultipleLong(KernelPatcher::KernelID, &route, 1);
    if (!csValidateRouted)
        patcher.clearError();
    SYSLOG(DRV_NAME, "bluetoothd page patches %s", csValidateRouted ? "routed" : "failed to route");
    publishCounters();
}

} // namespace

void WbsPatcher::init() {
    publishCall = thread_call_allocate(publishDeferred, nullptr);
    msbcPatchEnabled = (getKernelVersion() == KernelVersion::Tahoe) && !checkKernelArgument("-intelwbsoff");
    anyBuildPatches = checkKernelArgument("-intelwbsanybuild");
    verifyFixEnabled = !checkKernelArgument("-intelwbsnoverifyfix");

    if (verifyFixEnabled) {
        pageLock = IOLockAlloc();
        pageSnapshot = static_cast<uint8_t *>(IOMalloc(PAGE_SIZE));
        verifyCopyLock = IOLockAlloc();
        verifyCopy = verifyCopyLock ? static_cast<uint8_t *>(IOMalloc(kVerifyCopySize)) : nullptr;
    }

    lilu.onKextLoadForce(&kextIOUSBHostFamily, 1, processKext);
    if (msbcPatchEnabled && verifyFixEnabled)
        lilu.onPatcherLoadForce(processPatcher);

    publishCounters();
}
