#import <Foundation/Foundation.h>
#import "CSIOSGamePadView.h"
#include "CSIOSTitleVideoBridge.h"
#include "CSTitleVideoSettings.hpp"
#include <memory>
#include <mutex>

namespace {
class NativeVideoTarget final: public csios::TitleVideoTarget {
    __weak CSIOSGamePadView* view_;
    NSURL* __strong url_;
public:
    NativeVideoTarget(CSIOSGamePadView* v,NSURL* u):view_(v),url_(u){}
    bool store(csios::TitleVideoPreferences p) noexcept override {
        @autoreleasepool {
            @try {
                // One host-only preference record, independent of game saves.
                NSDictionary* d=@{@"schema":@1,@"fps":@(p.fps),@"gamePadPercent":@(p.gamePadPercent)};
                NSError* error=nil;
                NSData* bytes=[NSPropertyListSerialization dataWithPropertyList:d format:NSPropertyListBinaryFormat_v1_0 options:0 error:&error];
                return bytes && [bytes writeToURL:url_ options:NSDataWritingAtomic error:&error];
            } @catch(NSException* e){(void)e;return false;}
        }
    }
    void queue(csios::TitleVideoConfiguration c) noexcept override {
        @autoreleasepool {
            // The view's existing bridge marshals this immutable value onto main
            // then the serial renderer queue. No external guest clock/tick.
            CSIOSGamePadView* view=view_;
            if(view) [view queueVerifiedTitleVideoConfiguration:c];
        }
    }
};
csios::TitleVideoPreferences restore(NSURL* url){
    csios::TitleVideoPreferences prefs;
    id size=nil;
    if(![url getResourceValue:&size forKey:NSURLFileSizeKey error:nil]||![size isKindOfClass:NSNumber.class]||[(NSNumber*)size unsignedLongLongValue]>65536)return prefs;
    NSData* data=[NSData dataWithContentsOfURL:url options:0 error:nil];if(!data)return prefs;
    id record=[NSPropertyListSerialization propertyListWithData:data options:NSPropertyListImmutable format:nullptr error:nil];
    if(![record isKindOfClass:NSDictionary.class])return prefs;
    NSDictionary* d=record;
    NSNumber* schema=d[@"schema"],*fps=d[@"fps"],*scale=d[@"gamePadPercent"];
    if(![schema isKindOfClass:NSNumber.class]||schema.unsignedIntValue!=1||![fps isKindOfClass:NSNumber.class]||![scale isKindOfClass:NSNumber.class])return prefs;
    if(csios::validFPS(fps.unsignedIntValue))prefs.fps=fps.unsignedIntValue;
    if(csios::validScale(scale.unsignedIntValue))prefs.gamePadPercent=scale.unsignedIntValue;
    return prefs;
}
std::mutex g_mutex;
csios::TitlePageGate g_gate;
std::unique_ptr<NativeVideoTarget> g_target;
std::unique_ptr<csios::TitleVideoSettings> g_settings;
}

bool CSIOSAttachTitleVideo(CSIOSGamePadView* view,NSURL* url,unsigned hz){
    if(!NSThread.isMainThread||!view||!url.isFileURL)return false;
    std::lock_guard<std::mutex> lock(g_mutex);if(g_settings)return false;
    auto saved=restore(url);
    g_target=std::make_unique<NativeVideoTarget>(view,url);
    g_settings=std::make_unique<csios::TitleVideoSettings>(*g_target,saved,hz,g_gate);
    g_settings->restoreAtBoot();return true;
}
extern "C" bool cs_title_video_open(uint64_t page){std::lock_guard<std::mutex> lock(g_mutex);return g_settings&&cs_native_title_page_active(page,CS_NATIVE_TITLE_VIDEO)&&g_settings->openVerifiedTitlePage(page);}
extern "C" void cs_title_video_close(uint64_t page){std::lock_guard<std::mutex> lock(g_mutex);if(g_settings)g_settings->closeTitlePage(page);}
extern "C" void cs_title_video_invalidate(){std::lock_guard<std::mutex> lock(g_mutex);if(g_settings)g_settings->invalidatePage();}
extern "C" unsigned cs_title_video_activate(uint64_t page,unsigned row,unsigned selected){
    std::lock_guard<std::mutex> lock(g_mutex);if(!g_settings||!cs_native_title_page_active(page,CS_NATIVE_TITLE_VIDEO))return CS_TV_INACTIVE;
    if(row>CS_TV_RESOLUTION_ROW)return CS_TV_INVALID;
    return static_cast<unsigned>(g_settings->activate(page,static_cast<csios::TitleVideoRow>(row),selected));
}
extern "C" bool cs_title_video_query(CSTitleVideoStatus* out){
    if(!out)return false;std::lock_guard<std::mutex> lock(g_mutex);if(!g_settings)return false;
    auto c=g_settings->configuration();*out={c.stored.fps,c.stored.gamePadPercent,c.presentation.hintedHz,c.presentation.builtinMultiplier};return true;
}
extern "C" void cs_title_video_screen_changed(unsigned hz){std::lock_guard<std::mutex> lock(g_mutex);if(g_settings)g_settings->displayChanged(hz);}
