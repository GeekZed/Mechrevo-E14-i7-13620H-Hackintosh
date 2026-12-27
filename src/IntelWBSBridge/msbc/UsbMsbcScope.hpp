#pragma once

#ifndef USB_MSBC_BRIDGE_TEST
#include <IOKit/IORegistryEntry.h>
#include <libkern/c++/OSNumber.h>
#endif

// Registry identity is available after enumeration and never sends USB requests.
static inline bool msbcCachedNumber(IORegistryEntry *entry, const char *key, uint32_t expected) {
    auto *number = entry ? OSDynamicCast(OSNumber, entry->getProperty(key)) : nullptr;
    return number && number->unsigned32BitValue() == expected;
}

static inline bool msbcCachedIntelAx101Device(IORegistryEntry *entry) {
    return msbcCachedNumber(entry, "idVendor", 0x8087) &&
           msbcCachedNumber(entry, "idProduct", 0x0026);
}

static inline bool msbcCachedMtkDevice(IORegistryEntry *entry) {
    return msbcCachedIntelAx101Device(entry);
}

static inline bool msbcCachedScoInterface(IORegistryEntry *entry) {
    return msbcCachedIntelAx101Device(entry) && msbcCachedNumber(entry, "bInterfaceNumber", 1);
}
