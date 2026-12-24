#pragma once
#import <QuartzCore/QuartzCore.h>
#import <Foundation/Foundation.h>
#include <stdint.h>

NS_ASSUME_NONNULL_BEGIN
#ifdef __cplusplus
extern "C" {
#endif
// Single retained main-scene CAMetalLayer, initialized on UIKit main thread.
// No direct Metal draws. MoltenVK owns its drawable pool and swapchain.
// Call before boot_runtime and never use for an external UIWindowScene.
BOOL cs_ios_native_prepare(CAMetalLayer *layer, uint32_t width, uint32_t height,
                           uint32_t screenHz, NSError * _Nullable * _Nullable error);
// Main thread before boot: installs the one upstream presentation window.
void cs_ios_native_attach_before_boot(void);
// Geometry/coverage atomics can be set while guest is active. After geometry
// update, call resize_on_bridge from renderer-bridge queue to mark swapchain stale.
void cs_ios_native_geometry(uint32_t width,uint32_t height,uint32_t screenHz);
void cs_ios_native_covered(BOOL covered);
void cs_ios_native_resize_on_bridge(void);
void cs_ios_native_detach_on_bridge(void); // call while Vulkan device is still valid
#ifdef __cplusplus
}
#endif
NS_ASSUME_NONNULL_END
