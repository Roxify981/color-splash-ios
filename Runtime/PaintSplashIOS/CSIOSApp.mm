// Original native app entry / lifecycle for the pinned Paint Splash adaptation.
// No title selection, ROM importer, or host options UI. Only linked code and
// the private immutable game tree may boot. The actual private title Settings
// and tutorial hooks are mandatory linked inputs; full device verification remains.
#import <UIKit/UIKit.h>
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include "CSFrozenPatchDir.hpp"
#include "CSIOSContentMods.hpp"
#include "CSIOSModCompatibility.h"
#include "CSIOSModCatalog.hpp"
#include "CSIOSNativeModProvider.h"
#include <string>
#include <thread>
#include "audio_out.h"
#include "deep_thread.h"
#include "gameid.h"
#include "game_state.h"
#include "gx2/gx2.h"
#include "one_picture.h"
#include "platform.h"
#include "real60.h"
#include "runtime.h"
#include "savestate.h"
#include "vk/vk_window.h"
#import "CSIOSGamePadView.h"
#import "CSIOSInputCoordinator.h"
#include "CSIOSTitleVideoBridge.h"
#include "CSIOSNativeTitlePage.h"
#include "CSNativeMenuInputPriority.hpp"

extern "C" bool cs_ios_scan_dropped_mods_at_boot(const char*,uint32_t);
extern "C" void cs_ios_schedule_dropped_mods_scan(void);
extern "C" bool cs_ios_bind_native_mod_picker_presenter(void*);
extern "C" bool cs_native_tutorial_init() noexcept;
// Bounded, user-visible diagnostics for the R6 device test. Only static
// event names and numeric state/quality values; no addresses or save data.
extern "C" void cs_ios_settings_trace(const char* event,unsigned state,unsigned mask,unsigned value) noexcept {
    static std::atomic<unsigned> count{0};
    if(!event || count.fetch_add(1,std::memory_order_relaxed)>=96) return;
    @autoreleasepool {
      @try {
        NSString* name=[NSString stringWithUTF8String:event];
        if(!name)return;
        static dispatch_queue_t queue; static dispatch_once_t once;
        dispatch_once(&once,^{queue=dispatch_queue_create("colorsplash.r6.diagnostics",DISPATCH_QUEUE_SERIAL);});
        dispatch_async(queue,^{ @autoreleasepool { @try {
          NSFileManager* fm=NSFileManager.defaultManager;
          NSURL* dir=[fm URLsForDirectory:NSDocumentDirectory inDomains:NSUserDomainMask].firstObject;
          if(!dir)return;
          NSURL* file=[dir URLByAppendingPathComponent:@"ColorSplash-R6-Diagnostics.txt"];
          NSData* row=[[NSString stringWithFormat:@"R6 %@ state=%u action=0x%02x value=%u\n",name,state,mask&0xffu,value] dataUsingEncoding:NSUTF8StringEncoding];
          if(!row)return;
          static BOOL started=NO; NSError* error=nil;
          if(!started){started=[row writeToURL:file options:NSDataWritingAtomic error:&error];return;}
          NSFileHandle* handle=[NSFileHandle fileHandleForWritingAtPath:file.path];
          if(handle){[handle seekToEndOfFile];[handle writeData:row];[handle closeFile];}
        } @catch(NSException* e){(void)e;} } });
      } @catch(NSException* e){(void)e;}
    }
}
// Both the stock Color Splash menu (where Settings is entered) and its
// native Settings dialog own the real touchscreen. This is presentation/input
// routing only: never create a page or alter guest state based on this flag.
extern "C" bool cs_ios_guest_menu_owns_touch(void) {
    return csios::nativeMenuOwnsTouch(cs_native_title_dialog_visible(),game_state::now(),
        game_state::kOffTv,game_state::kMenu);
}
int fs_save_writes();

namespace {
std::atomic<bool> gBootClaimed{false};
std::atomic<bool> gNativeReady{false};
std::atomic<bool> gInactive{true};
// Pinned before UIApplicationMain so no lazy guest timing query sees an inherited uncapped setting.
bool gOriginalCadenceConfigured=false;
std::string filePath(NSURL* url) {
    const char* p=url.fileSystemRepresentation; return p ? std::string(p) : std::string();
}
bool makeFolder(NSURL* url,NSError** err) {
    return url && [[NSFileManager defaultManager] createDirectoryAtURL:url withIntermediateDirectories:YES attributes:nil error:err];
}
bool knownTitle(uint64_t id) { return id==0x000500001f600a00ull || id==0x000500001f600b00ull || id==0x000500001f600900ull; }
std::string gameLanguage(const std::string& releaseName) {
    const std::string offered = releaseName=="CS-JPN" ? "ja" : releaseName=="CS-EUR" ? "en fr de it es nl pt ru" : "en fr es";
    for(NSString* raw in [NSLocale preferredLanguages]) {
        NSString* lang=[[NSLocale localeWithLocaleIdentifier:raw] objectForKey:NSLocaleLanguageCode];
        if(lang.length!=2) continue;
        std::string value(lang.UTF8String ?: "");
        if(value.size()==2 && (" "+offered+" ").find(" "+value+" ")!=std::string::npos) return value;
    }
    return offered.substr(0,2);
}
}

@interface CSIOSGameController : UIViewController
- (void)setAppInactive:(BOOL)inactive;
- (void)beginNativeSaveGrace;
@end
@implementation CSIOSGameController {
    CSIOSGamePadView *_gameView;
    CSIOSInputCoordinator *_inputs;
    CADisplayLink *_inputHeartbeat;
    BOOL _didAppear;
    BOOL _reportedFailure;
    UIBackgroundTaskIdentifier _saveGraceTask;
    uint64_t _saveGraceEpoch;
    BOOL _saveGraceArmed;
}
- (void)loadView {
    _saveGraceTask=UIBackgroundTaskInvalid;
    _gameView=[[CSIOSGamePadView alloc] initWithFrame:CGRectZero];
    self.view=_gameView;
    _inputs=[[CSIOSInputCoordinator alloc] initWithGameView:_gameView];
    __weak CSIOSGameController* weakSelf=self;
    _gameView.onDirectStylusActive=^{ CSIOSGameController* owner=weakSelf; if(owner) [owner->_inputs noteDirectTouch]; };
    _gameView.onGamePadReadyChanged=^(BOOL ready) {
        CSIOSGameController* owner=weakSelf;
        if(owner) [owner->_inputs setGameInputActive:ready&&!gInactive.load()];
    };
    _gameView.onScreenRateChanged=^(unsigned maxHz) {
        if(gNativeReady.load()) cs_title_video_screen_changed(maxHz ? maxHz : 60u);
    };
    [_inputs setGameInputActive:NO];
    _inputHeartbeat=[CADisplayLink displayLinkWithTarget:self selector:@selector(inputTick:)];
    _inputHeartbeat.preferredFramesPerSecond=60; // UI/input only, no guest tick or renderer pacing
    [_inputHeartbeat addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
    _inputHeartbeat.paused=YES;
}
- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return UIInterfaceOrientationMaskLandscape; }
- (BOOL)prefersStatusBarHidden { return YES; }
- (BOOL)prefersHomeIndicatorAutoHidden { return YES; }
- (void)inputTick:(CADisplayLink*)link {
    if(!gInactive.load() && _gameView.isGamePadReady) [_inputs heartbeatAtTimestamp:link.timestamp];
}
- (void)presentBootFailure:(NSString*)message {
    if(_reportedFailure) return; _reportedFailure=YES;
    [_inputs setGameInputActive:NO]; [_gameView setSurfaceActive:NO]; _inputHeartbeat.paused=YES;
    UIAlertController* error=[UIAlertController alertControllerWithTitle:@"Unable to start game" message:message preferredStyle:UIAlertControllerStyleAlert];
    [error addAction:[UIAlertAction actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:nil]];
    [self presentViewController:error animated:YES completion:nil];
}
- (void)viewDidAppear:(BOOL)animated {
    [super viewDidAppear:animated];
    if(_didAppear) return; _didAppear=YES;
    if(gBootClaimed.exchange(true)) { [self presentBootFailure:@"The game runtime is already initialized in this process."]; return; }
    cs_ios_settings_trace("launch",0,0,6);
    // Render one brief non-interactive revision marker; not a launcher or menu.
    UILabel* revision=[[UILabel alloc]initWithFrame:CGRectZero];
    revision.text=@"Color Splash R6";
    revision.textColor=UIColor.whiteColor;
    revision.backgroundColor=[UIColor colorWithWhite:0.05 alpha:0.8];
    revision.textAlignment=NSTextAlignmentCenter;
    revision.font=[UIFont systemFontOfSize:13 weight:UIFontWeightSemibold];
    revision.userInteractionEnabled=NO;
    revision.translatesAutoresizingMaskIntoConstraints=NO;
    [self.view addSubview:revision];
    [NSLayoutConstraint activateConstraints:@[
       [revision.topAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.topAnchor constant:6],
       [revision.centerXAnchor constraintEqualToAnchor:self.view.centerXAnchor],
       [revision.widthAnchor constraintEqualToConstant:150],
       [revision.heightAnchor constraintEqualToConstant:26]
    ]];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,2*NSEC_PER_SEC),dispatch_get_main_queue(),^{[revision removeFromSuperview];});
    if(!gOriginalCadenceConfigured) { [self presentBootFailure:@"The original game timing could not be configured."]; return; }
    NSURL* bundle=[NSBundle mainBundle].resourceURL;
    NSURL* game=[bundle URLByAppendingPathComponent:@"Game" isDirectory:YES];
    NSURL* frozenPacks=[bundle URLByAppendingPathComponent:@"FixedPatches" isDirectory:YES];
    NSFileManager* fm=[NSFileManager defaultManager]; NSError* error=nil;
    // Sideload signers may omit empty ZIP directory entries. Verify the exact
    // child of the existing signed resource root: absent is no external packs;
    // any existing nonempty, linked, inaccessible or improper path is invalid.
    const auto patchDirectory=colorsplash::inspectFrozenPatchDirectory(filePath(bundle));
    if(patchDirectory==colorsplash::FrozenPatchDirectoryState::Invalid) {
        [self presentBootFailure:@"The signed build has an unexpected external code-patch folder. A matching private AOT build is required."]; return;
    }
    if(patchDirectory==colorsplash::FrozenPatchDirectoryState::Missing) LOG("[ios] signed bundle omits empty FixedPatches; no external packs");
    if(![fm fileExistsAtPath:[[game URLByAppendingPathComponent:@"code/main.rpx"] path]] || ![fm fileExistsAtPath:[[game URLByAppendingPathComponent:@"content"] path]]) {
        [self presentBootFailure:@"The compiled game's private resource bundle is missing. Install the matching complete build."];return;
    }
    NSURL* support=[[fm URLsForDirectory:NSApplicationSupportDirectory inDomains:NSUserDomainMask].firstObject URLByAppendingPathComponent:@"ColorSplash" isDirectory:YES];
    NSURL* cache=[[fm URLsForDirectory:NSCachesDirectory inDomains:NSUserDomainMask].firstObject URLByAppendingPathComponent:@"ColorSplash" isDirectory:YES];
    NSURL* saves=[support URLByAppendingPathComponent:@"Saves" isDirectory:YES];
    NSURL* mods=[support URLByAppendingPathComponent:@"ContentPacks" isDirectory:YES];
    // Ordinary app-private Application Support data survives relaunch/update.
    // The standard after-first-unlock protection also permits a normal save
    // already underway to finish during a short iOS background grace period.
    NSDictionary* saveProtection=@{NSFileProtectionKey:NSFileProtectionCompleteUntilFirstUserAuthentication};
    if(![fm createDirectoryAtURL:saves withIntermediateDirectories:YES attributes:saveProtection error:&error]||
        !makeFolder(mods,&error)||!makeFolder(cache,&error)) { [self presentBootFailure:@"Private save/cache folders could not be created."];return; }
    // Startup uses the signed immutable game directory. User-dropped mods are
    // handled by the independent data overlay (not this frozen code-patch dir).
    config::game_dir=filePath(game);config::save_dir=filePath(saves);config::cache_dir=filePath(cache);config::packs_dir=filePath(frozenPacks);config::code_dir.clear();
    if(![_gameView prepareForNativeBoot:&error]) { [self presentBootFailure:error.localizedDescription ?: @"The native GamePad window could not be initialized."];return; }
    [_gameView setSurfaceActive:!gInactive.load()];
    CSIOSGameController* owner=self; // retain controller through one-shot boot
    auto modRoot=filePath(mods);
    auto modPrefs=filePath([support URLByAppendingPathComponent:@"ModPreferences.txt"]);
    NSURL* videoPrefs=[support URLByAppendingPathComponent:@"VideoPrefs.plist"];
    pthread_detach(platform::deep_thread([owner,modRoot,modPrefs,videoPrefs] {
        @autoreleasepool {
        platform::set_thread_name("ios-boot");
        const auto rpx=gameid::game_rpx_path(config::game_dir); const auto tid=gameid::title_id(config::game_dir);
        const auto* build=gameid::by_sha256(gameid::sha256_file(rpx));
        if(!build||!knownTitle(tid)||(build->releaseId==release::Id::CS_EUR)!=(tid==0x000500001f600b00ull)) {
            dispatch_async(dispatch_get_main_queue(),^{[owner presentBootFailure:@"The packaged game revision does not match a supported private build."];}); return;
        }
        char titleID[17]; snprintf(titleID,sizeof titleID,"%016llx",(unsigned long long)tid);
        // Native account slot/user + common + MLC data remain local and are
        // namespaced by exact full title ID, not an installation's bundle or Documents.
        config::save_dir+="/"+std::string(titleID);
        NSURL* titleSave=[NSURL fileURLWithPath:[NSString stringWithUTF8String:config::save_dir.c_str()] isDirectory:YES];
        NSError* saveError=nil;
        if(![[NSFileManager defaultManager] createDirectoryAtURL:titleSave withIntermediateDirectories:YES
                attributes:@{NSFileProtectionKey:NSFileProtectionCompleteUntilFirstUserAuthentication} error:&saveError]) {
            dispatch_async(dispatch_get_main_queue(),^{[owner presentBootFailure:@"The private native game save directory is unavailable."];});return;
        }
        std::string modError;
        // Exact permitted RPX hash/region prevalidated by build preflight. The
        // data-only resolver starts empty. Host scanner/preparation/UI will
        // publish validated snapshots at a real safe resource reload boundary.
        const unsigned revision=tid==0x000500001f600b00ull ? 0u : 16u;
        const auto baseContent=config::game_dir+"/content";
        const bool contentStoreReady=cs_ios_bind_content_compatibility(baseContent.c_str(),modRoot.c_str(),titleID,revision)&&
            cs_ios_content_mods::initialize(modRoot,{titleID,revision},modError);
        // Private Files scan runs synchronously on this boot worker, not UIKit.
        // A failed or incomplete scan leaves the immutable base game usable.
        if(contentStoreReady&&cs_ios_mod_catalog::initialize(modPrefs,modRoot,{titleID,revision})) {
            if(!cs_ios_scan_dropped_mods_at_boot(titleID,revision)) LOG("[ios] content mod scan incomplete; preserving validated baseline");
            if(!cs_ios_register_native_mods_page()) LOG("[ios] native mods page unavailable");
        } else LOG("[ios] mod preferences unavailable; booting unmodified content");
        cs_ios_mod_catalog::markGuestStarted(); // no live asset cache mutation
        const auto releaseName=std::string(release::name_of(gameid::dump_release(build->releaseId,tid)));
        const auto language=gameLanguage(releaseName);
        setenv("PAINTSPLASH_RELEASE",releaseName.c_str(),1);setenv("PAINTSPLASH_LANGUAGE",language.c_str(),1);
        // These MUST equal the reviewed offline builtin snapshot. Native-60 code
        // patches change guest timing; 120 visual interpolation is renderer-only.
        setenv("PAINTSPLASH_CS_TASK_PERF","1",1);setenv("PAINTSPLASH_SKIP_FADE","0",1);
        real60::set(false);one_picture::want(true);
        boot_runtime(); // patched: exact prelinked RPX/patch identity, no JIT
        // No host state picker, auto snapshot, or restore-on-restart. A cold
        // launch starts the game's genuine title path and reads native saves.
        ss::set_start_hold(false);ss::set_auto_interval(0);
        if(!cs_native_tutorial_init()) LOG("[ios] bounded native tutorial prompt arena unavailable");
        gfx::init();     // same worker ordering as verified upstream desktop host
        dispatch_sync(dispatch_get_main_queue(),^{
            [owner->_gameView rendererDidStart];
            if(!cs_ios_bind_native_mod_picker_presenter((__bridge void*)owner)) LOG("[ios] native Files picker handoff unavailable");
            auto hz=owner->_gameView.window.screen.maximumFramesPerSecond;
            if(!CSIOSAttachTitleVideo(owner->_gameView,videoPrefs,hz>0?(unsigned)hz:60u))
                LOG("[ios] video preference bridge unavailable");
            gNativeReady.store(true);
            [owner setAppInactive:gInactive.load()];
        }); // UIKit never waits on this worker; no circular sync dependency
        start_game_thread(); // real guest scheduler owns all gameplay updates
        } // autoreleasepool for native boot worker
    }));
}
- (void)finishNativeSaveGrace:(uint64_t)epoch {
    if(!_saveGraceArmed||epoch!=_saveGraceEpoch)return;
    _saveGraceArmed=NO;
    UIBackgroundTaskIdentifier task=_saveGraceTask;_saveGraceTask=UIBackgroundTaskInvalid;
    if(task!=UIBackgroundTaskInvalid)[UIApplication.sharedApplication endBackgroundTask:task];
}
- (void)beginNativeSaveGrace {
    if(_saveGraceArmed||!gInactive.load()||!gNativeReady.load())return;
    const uint64_t epoch=++_saveGraceEpoch;
    _saveGraceArmed=YES;
    __weak CSIOSGameController* weakSelf=self;
    _saveGraceTask=[UIApplication.sharedApplication beginBackgroundTaskWithName:@"Finish native game save" expirationHandler:^{
        [weakSelf finishNativeSaveGrace:epoch];
    }];
    if(_saveGraceTask==UIBackgroundTaskInvalid){_saveGraceArmed=NO;return;}
    // Observe the existing scheduler's pause and ordinary SAVE/FSClose
    // transaction completion. Never write/rename an unfinished save or keep
    // the game running beyond a short bounded OS-authorized grace.
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(8);
        while(gInactive.load()&&std::chrono::steady_clock::now()<deadline){
            ss::wait_left(100);
            if(ss::paused()&&fs_save_writes()==0)break;
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
        dispatch_async(dispatch_get_main_queue(),^{[weakSelf finishNativeSaveGrace:epoch];});
    });
}
- (void)setAppInactive:(BOOL)inactive {
    const bool wasInactive=gInactive.exchange(inactive);
    if(!inactive)[self finishNativeSaveGrace:_saveGraceEpoch];
    _inputHeartbeat.paused=inactive;
    [_inputs setGameInputActive:!inactive&&_gameView.isGamePadReady];
    [_gameView setSurfaceActive:!inactive];
    if(gNativeReady.load()) {
        if(inactive) {cs_native_title_page_invalidate();cs_title_video_invalidate();}
        else {auto hz=_gameView.window.screen.maximumFramesPerSecond;cs_title_video_screen_changed(hz>0?(unsigned)hz:60u);if(wasInactive)cs_ios_schedule_dropped_mods_scan();}
        ss::set_pause(ss::kPauseBackground,inactive);
        // Existing SDL output pause/resume retains actual supplied media only.
        // No new audio generation or separate user-facing settings.
        audio::set_paused(inactive);
    }
}
- (void)dealloc { [_inputHeartbeat invalidate]; [_inputs shutdown]; }
@end

@interface CSIOSAppDelegate : UIResponder <UIApplicationDelegate>
@property(nonatomic,strong) UIWindow* window;
@end
@implementation CSIOSAppDelegate {
    CSIOSGameController* _game;
}
- (BOOL)application:(UIApplication*)application didFinishLaunchingWithOptions:(NSDictionary*)options {
    (void)application;(void)options;
    SDL_SetMainReady();
    self.window=[[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
    _game=[CSIOSGameController new];self.window.rootViewController=_game;[self.window makeKeyAndVisible];return YES;
}
- (void)applicationDidBecomeActive:(UIApplication*)application { (void)application;[_game setAppInactive:NO]; }
- (void)applicationWillResignActive:(UIApplication*)application { (void)application;[_game setAppInactive:YES]; }
- (void)applicationDidEnterBackground:(UIApplication*)application { (void)application;[_game beginNativeSaveGrace]; }
@end

int main(int argc,char* argv[]) {
    // These presentation FPS options never change guest VSync/tick behavior.
    gOriginalCadenceConfigured=(::setenv("PAINTSPLASH_UNCAPPED","0",1)==0);
    @autoreleasepool { return UIApplicationMain(argc,argv,nil,NSStringFromClass([CSIOSAppDelegate class])); }
}
