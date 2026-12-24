// Original native app entry / lifecycle for the pinned Paint Splash adaptation.
// No title selection, file importer, or native options UI. Only linked code and
// the private immutable game tree may boot. Actual title/settings integration
// remains a separate required native hook; do not ship this alone as a port.
#import <UIKit/UIKit.h>
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <atomic>
#include <cstdlib>
#include <string>
#include <thread>
#include "audio_out.h"
#include "deep_thread.h"
#include "gameid.h"
#include "gx2/gx2.h"
#include "one_picture.h"
#include "platform.h"
#include "real60.h"
#include "runtime.h"
#include "savestate.h"
#include "vk/vk_window.h"
#import "CSIOSGamePadView.h"
#import "CSIOSInputCoordinator.h"

namespace {
std::atomic<bool> gBootClaimed{false};
std::atomic<bool> gNativeReady{false};
std::atomic<bool> gInactive{true};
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
@end
@implementation CSIOSGameController {
    CSIOSGamePadView *_gameView;
    CSIOSInputCoordinator *_inputs;
    CADisplayLink *_inputHeartbeat;
    BOOL _didAppear;
    BOOL _reportedFailure;
}
- (void)loadView {
    _gameView=[[CSIOSGamePadView alloc] initWithFrame:CGRectZero];
    self.view=_gameView;
    _inputs=[[CSIOSInputCoordinator alloc] initWithGameView:_gameView];
    __weak CSIOSGameController* weakSelf=self;
    _gameView.onDirectStylusActive=^{ CSIOSGameController* owner=weakSelf; if(owner) [owner->_inputs noteDirectTouch]; };
    _gameView.onGamePadReadyChanged=^(BOOL ready) {
        CSIOSGameController* owner=weakSelf;
        if(owner) [owner->_inputs setGameInputActive:ready&&!gInactive.load()];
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
    NSURL* bundle=[NSBundle mainBundle].resourceURL;
    NSURL* game=[bundle URLByAppendingPathComponent:@"Game" isDirectory:YES];
    NSURL* frozenPacks=[bundle URLByAppendingPathComponent:@"FixedPatches" isDirectory:YES];
    NSFileManager* fm=[NSFileManager defaultManager]; NSError* error=nil;
    NSArray<NSURL*>* patchContents=[fm contentsOfDirectoryAtURL:frozenPacks includingPropertiesForKeys:nil options:0 error:&error];
    if(!patchContents || patchContents.count) { [self presentBootFailure:@"The signed build has an unexpected external code-patch folder. A matching private AOT build is required."]; return; }
    if(![fm fileExistsAtPath:[[game URLByAppendingPathComponent:@"code/main.rpx"] path]] || ![fm fileExistsAtPath:[[game URLByAppendingPathComponent:@"content"] path]]) {
        [self presentBootFailure:@"The compiled game's private resource bundle is missing. Install the matching complete build."];return;
    }
    NSURL* support=[[fm URLsForDirectory:NSApplicationSupportDirectory inDomains:NSUserDomainMask].firstObject URLByAppendingPathComponent:@"ColorSplash" isDirectory:YES];
    NSURL* cache=[[fm URLsForDirectory:NSCachesDirectory inDomains:NSUserDomainMask].firstObject URLByAppendingPathComponent:@"ColorSplash" isDirectory:YES];
    NSURL* saves=[support URLByAppendingPathComponent:@"Saves" isDirectory:YES];
    NSURL* states=[support URLByAppendingPathComponent:@"States" isDirectory:YES];
    NSURL* mods=[support URLByAppendingPathComponent:@"ContentPacks" isDirectory:YES];
    if(!makeFolder(saves,&error)||!makeFolder(states,&error)||!makeFolder(mods,&error)||!makeFolder(cache,&error)) { [self presentBootFailure:@"Private save/cache folders could not be created."];return; }
    // Startup uses the signed immutable game directory. User-dropped mods are
    // handled by the independent data overlay (not this frozen code-patch dir).
    config::game_dir=filePath(game);config::save_dir=filePath(saves);config::cache_dir=filePath(cache);config::packs_dir=filePath(frozenPacks);config::code_dir.clear();
    const auto statePath=filePath(states);setenv("PAINTSPLASH_STATE_DIR",statePath.c_str(),1);
    if(![_gameView prepareForNativeBoot:&error]) { [self presentBootFailure:error.localizedDescription ?: @"The native GamePad window could not be initialized."];return; }
    [_gameView setSurfaceActive:!gInactive.load()];
    CSIOSGameController* owner=self; // retain controller through one-shot boot
    pthread_detach(platform::deep_thread([owner] {
        platform::set_thread_name("ios-boot");
        const auto rpx=gameid::game_rpx_path(config::game_dir); const auto tid=gameid::title_id(config::game_dir);
        const auto* build=gameid::by_sha256(gameid::sha256_file(rpx));
        if(!build||!knownTitle(tid)) {
            dispatch_async(dispatch_get_main_queue(),^{[owner presentBootFailure:@"The packaged game revision does not match a supported private build."];}); return;
        }
        const auto releaseName=std::string(release::name_of(gameid::dump_release(build->releaseId,tid)));
        const auto language=gameLanguage(releaseName);
        setenv("PAINTSPLASH_RELEASE",releaseName.c_str(),1);setenv("PAINTSPLASH_LANGUAGE",language.c_str(),1);
        // These MUST equal the reviewed offline builtin snapshot. Native-60 code
        // patches change guest timing; 120 visual interpolation is renderer-only.
        setenv("PAINTSPLASH_CS_TASK_PERF","1",1);setenv("PAINTSPLASH_SKIP_FADE","0",1);
        real60::set(false);one_picture::want(true);
        boot_runtime(); // patched: exact prelinked RPX/patch identity, no JIT
        gfx::init();     // same worker ordering as verified upstream desktop host
        dispatch_sync(dispatch_get_main_queue(),^{
            [owner->_gameView rendererDidStart];gNativeReady.store(true);
            [owner setAppInactive:gInactive.load()];
        }); // UIKit never waits on this worker; no circular sync dependency
        start_game_thread(); // real guest scheduler owns all gameplay updates
    }));
}
- (void)setAppInactive:(BOOL)inactive {
    gInactive.store(inactive);
    _inputHeartbeat.paused=inactive;
    [_inputs setGameInputActive:!inactive&&_gameView.isGamePadReady];
    [_gameView setSurfaceActive:!inactive];
    if(gNativeReady.load()) {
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
@end

int main(int argc,char* argv[]) {
    @autoreleasepool { return UIApplicationMain(argc,argv,nil,NSStringFromClass([CSIOSAppDelegate class])); }
}
