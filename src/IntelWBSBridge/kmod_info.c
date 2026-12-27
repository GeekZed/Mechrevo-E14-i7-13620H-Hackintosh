#include <mach/mach_types.h>

extern kern_return_t _start(kmod_info_t *ki, void *data);
extern kern_return_t _stop(kmod_info_t *ki, void *data);

extern kern_return_t IntelWBSBridge_kern_start(kmod_info_t *ki, void *data);
extern kern_return_t IntelWBSBridge_kern_stop(kmod_info_t *ki, void *data);

KMOD_EXPLICIT_DECL(com.zed.IntelWBSBridge, "1.0.0", _start, _stop)

__attribute__((visibility("hidden"))) kmod_start_func_t *_realmain = IntelWBSBridge_kern_start;
__attribute__((visibility("hidden"))) kmod_stop_func_t *_antimain = IntelWBSBridge_kern_stop;
__attribute__((visibility("hidden"))) int _kext_apple_cc = __APPLE_CC__;
