#import "CSIOSNativeWindow.h"
#include <TargetConditionals.h>
#if !TARGET_OS_IOS
#error CSIOSNativeWindow is an iPhone/iPad platform module.
#endif
#ifndef VK_USE_PLATFORM_METAL_EXT
#error Build both this module and upstream Volk with VK_USE_PLATFORM_METAL_EXT.
#endif
#include "vk/native_window.h"
#include "vk/vk_window.h"
#include <atomic>
#include <climits>
#include <algorithm>
#include <string>
#include <time.h>

// Definition of the non-Android, opaque ANativeWindow interface declared by
// upstream vk/native_window.h. Non-Android acquire/release are no-ops there;
// therefore this single process-lifetime object retains its CAMetalLayer.
// UIKit owns the UIView; the window remains alive through swapchain teardown.
struct ANativeWindow {
    CAMetalLayer *__strong layer;
    std::atomic<uint64_t> extent{0}; // paired dimensions, no torn resize
    std::atomic<uint32_t> maxHz{60};
    std::atomic<bool> covered{false};
    std::string molvkPath;
    ANativeWindow(CAMetalLayer *l, const char *path):layer(l),molvkPath(path){}
};
namespace {
std::atomic<ANativeWindow*> mainWindow{nullptr};
uint64_t pack(uint32_t w,uint32_t h) noexcept {
    // Upstream physical dimensions are internally packed into two 16-bit fields.
    if(!w || !h || w>=65536 || h>=65536) return 0;
    return (static_cast<uint64_t>(w)<<32)|h;
}
ANativeWindow* getWindow(){return mainWindow.load(std::memory_order_acquire);}
BOOL fail(NSError **error,NSString* message){
    if(error)*error=[NSError errorWithDomain:@"PaintSplash.iOS.Window" code:1
        userInfo:@{NSLocalizedDescriptionKey:message}];
    return NO;
}
}
extern "C" BOOL cs_ios_native_prepare(CAMetalLayer *layer,uint32_t w,uint32_t h,
                                      uint32_t hz,NSError **error) {
    if(!NSThread.isMainThread||!layer||!pack(w,h))
        return fail(error,@"The GamePad surface must have a positive extent on the main thread.");
    auto* existing=getWindow();
    if(existing) return existing->layer==layer ? YES :
        fail(error,@"A second GamePad or external TV window is not supported.");
    NSString* frameworkPath=[NSBundle.mainBundle.privateFrameworksPath
       stringByAppendingPathComponent:@"MoltenVK.framework/MoltenVK"];
    if(!frameworkPath.length || ![NSFileManager.defaultManager isReadableFileAtPath:frameworkPath])
        return fail(error,@"The signed iPhoneOS MoltenVK framework is missing inside the app.");
    const char *path=frameworkPath.fileSystemRepresentation;
    if(!path)return fail(error,@"The embedded MoltenVK framework path is unavailable.");
    // Value initialized before atomic publication; retained once until process exit.
    auto* window=new ANativeWindow(layer,path);
    window->extent.store(pack(w,h));
    window->maxHz.store(hz?hz:60);
    mainWindow.store(window,std::memory_order_release);
    return YES;
}
extern "C" void cs_ios_native_attach_before_boot(void){
    if(auto* w=getWindow()) {
        gfx::set_drc_window(nullptr); // no second screen
        gfx::set_window(w);
    }
}
extern "C" void cs_ios_native_geometry(uint32_t w,uint32_t h,uint32_t hz) {
    if(auto* native=getWindow()){
        native->extent.store(pack(w,h),std::memory_order_release);
        native->maxHz.store(hz?hz:60,std::memory_order_relaxed);
    }
}
extern "C" void cs_ios_native_covered(BOOL covered) {
    if(auto* w=getWindow())w->covered.store(covered,std::memory_order_release);
}
extern "C" void cs_ios_native_resize_on_bridge(void) {
    if(auto* w=getWindow())gfx::set_window(w); // same handle marks swapchain stale
}
extern "C" void cs_ios_native_detach_on_bridge(void) {
    if(auto* w=getWindow()) {
        w->covered.store(true,std::memory_order_release);
        gfx::set_drc_window(nullptr);
        gfx::set_window(nullptr); // upstream drains and destroys the old swapchain
    }
}
int32_t ANativeWindow_getWidth(ANativeWindow* w){
    return w?static_cast<int32_t>(w->extent.load(std::memory_order_acquire)>>32):0;
}
int32_t ANativeWindow_getHeight(ANativeWindow* w){
    return w?static_cast<int32_t>(w->extent.load(std::memory_order_acquire)&UINT32_MAX):0;
}
namespace gfx::native_window {
// No naked .dylib or outside executable download. Upstream's load_vulkan()
// resolves vkGetInstanceProcAddr from this embedded dynamic framework.
const char* vulkan_library(){auto* w=getWindow();return w?w->molvkPath.c_str():"";}
std::vector<const char*> instance_extensions(){
    return {VK_KHR_SURFACE_EXTENSION_NAME,VK_EXT_METAL_SURFACE_EXTENSION_NAME};
}
VkResult create_surface(VkInstance instance,ANativeWindow* w,VkSurfaceKHR* out){
    if(!w||w!=getWindow()||!w->layer||!out||!vkCreateMetalSurfaceEXT)
        return VK_ERROR_INITIALIZATION_FAILED;
    VkMetalSurfaceCreateInfoEXT info{};
    info.sType=VK_STRUCTURE_TYPE_METAL_SURFACE_CREATE_INFO_EXT;
    info.pLayer=w->layer;
    return vkCreateMetalSurfaceEXT(instance,&info,nullptr,out);
}
VkExtent2D extent(ANativeWindow* w,const VkSurfaceCapabilitiesKHR& caps){
    if(caps.currentExtent.width!=UINT32_MAX)return caps.currentExtent;
    const uint64_t wh=w?w->extent.load(std::memory_order_acquire):0;
    return {std::clamp(static_cast<uint32_t>(wh>>32),caps.minImageExtent.width,caps.maxImageExtent.width),
        std::clamp(static_cast<uint32_t>(wh),caps.minImageExtent.height,caps.maxImageExtent.height)};
}
bool mailbox_never_tears(){return false;}
bool covered(ANativeWindow* w){return !w||w->covered.load(std::memory_order_acquire)||!w->extent.load(std::memory_order_acquire);}
double display_rate(){auto* w=getWindow();return w?w->maxHz.load(std::memory_order_relaxed):60.0;}
int64_t slept(){
    // Same monotonic-vs-awake clock distinction as the upstream Apple platform.
    return static_cast<int64_t>(clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW))-
           static_cast<int64_t>(clock_gettime_nsec_np(CLOCK_UPTIME_RAW));
}
} // namespace gfx::native_window
