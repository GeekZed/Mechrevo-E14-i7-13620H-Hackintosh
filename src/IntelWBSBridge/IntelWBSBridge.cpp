//
//  IntelWBSBridge.cpp
//  IntelWBSBridge
//
//  Lilu plugin entry: unlocks 16 kHz HFP mSBC (WBS) for Intel AX101 (8087:0026)
//  on macOS 26 Tahoe (Build 25G342 / 25G241+).
//  Based on Dino-VN/MtkWireless (GPL-3.0-only).
//

#include <Headers/kern_api.hpp>
#include <Headers/kern_util.hpp>
#include <Headers/plugin_start.hpp>

#include "WbsPatcher.hpp"

static const char *bootargOff[] { "-intelwbsoff" };
static const char *bootargDebug[] { "-intelwbsdbg" };
static const char *bootargBeta[] { "-intelwbsbeta" };

static void pluginStart()
{
    WbsPatcher::init();
}

PluginConfiguration ADDPR(config) {
    xStringify(PRODUCT_NAME),
    parseModuleVersion(xStringify(MODULE_VERSION)),
    LiluAPI::AllowNormal | LiluAPI::AllowSafeMode,
    bootargOff,
    arrsize(bootargOff),
    bootargDebug,
    arrsize(bootargDebug),
    bootargBeta,
    arrsize(bootargBeta),
    KernelVersion::Tahoe,
    KernelVersion::Tahoe,
    pluginStart
};
