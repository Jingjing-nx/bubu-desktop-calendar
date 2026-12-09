// Run in a test .app containing the release artwork; pass a fresh scratch directory.
#import <Cocoa/Cocoa.h>
#import <objc/runtime.h>
#define main CalendarAppMain
#include "../mac/Wallpaper.m"
#undef main

static NSURL *scratch, *originalPhoto;
static NSDate *now;
static NSMutableDictionary<NSString *,NSURL *> *reported, *submitted;
static NSString *rejectDisplay;
static BOOL delayReadback, noOriginal;
static unsigned writes;

static void Check(BOOL ok, const char *message) {
    if (!ok) { fprintf(stderr,"FAIL: %s\n",message); exit(1); }
}

static NSDate *Local(int day, int hour, int minute) {
    NSCalendar *c=[[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
    c.timeZone=NSTimeZone.localTimeZone;
    NSDateComponents *parts=[NSDateComponents new];
    parts.year=2026; parts.month=12; parts.day=day; parts.hour=hour; parts.minute=minute;
    return [c dateFromComponents:parts];
}

// Only the test process sees the simulated clock, private directories and wallpaper service.
static void IsolateSystem(void) {
    Method dirs=class_getInstanceMethod(NSFileManager.class,@selector(URLsForDirectory:inDomains:));
    typedef NSArray *(*DirectoryLookup)(id, SEL, NSSearchPathDirectory, NSSearchPathDomainMask);
    DirectoryLookup realDirs=(DirectoryLookup)method_getImplementation(dirs);
    method_setImplementation(dirs,imp_implementationWithBlock(^NSArray *(NSFileManager *fm,NSSearchPathDirectory dir,NSSearchPathDomainMask domains) {
        if (domains==NSUserDomainMask && (dir==NSApplicationSupportDirectory || dir==NSLibraryDirectory)) return @[scratch];
        return realDirs(fm,@selector(URLsForDirectory:inDomains:),dir,domains);
    }));
    method_setImplementation(class_getClassMethod(NSDate.class,@selector(date)),imp_implementationWithBlock(^NSDate *(id cls) { return now; }));
    method_setImplementation(class_getInstanceMethod(NSWorkspace.class,@selector(desktopImageURLForScreen:)),
        imp_implementationWithBlock(^NSURL *(id ws,NSScreen *screen) { return noOriginal ? nil : (reported[DisplayKey(screen)] ?: originalPhoto); }));
    method_setImplementation(class_getInstanceMethod(NSWorkspace.class,@selector(desktopImageOptionsForScreen:)),
        imp_implementationWithBlock(^NSDictionary *(id ws,NSScreen *screen) { return @{}; }));
    method_setImplementation(class_getInstanceMethod(NSWorkspace.class,@selector(setDesktopImageURL:forScreen:options:error:)),
        imp_implementationWithBlock(^BOOL(id ws,NSURL *url,NSScreen *screen,NSDictionary *options,NSError **error) {
            NSString *key=DisplayKey(screen);
            if ([key isEqual:rejectDisplay]) return NO;
            writes++; submitted[key]=url;
            if (!delayReadback) reported[key]=url;
            return YES;
        }));
    IMP hidden=imp_implementationWithBlock(^(NSWindow *window) {});
    class_addMethod(PaperWindow.class,@selector(orderFrontRegardless),hidden,"v@:");
    class_addMethod(LeafPanel.class,@selector(orderFrontRegardless),hidden,"v@:");
}

@interface LockCheckApp : App @end
@implementation LockCheckApp
- (void)show:(id)sender {}
@end

static BOOL EveryScreenHas(NSDictionary *files, NSString *day) {
    for (NSScreen *screen in NSScreen.screens) {
        if (![files[DisplayKey(screen)] isEqual:LockFrameURL(day,LockFrameSize(screen))]) return NO;
    }
    return NSScreen.screens.count>0;
}

int main(int argc, char **argv) { @autoreleasepool {
    Check(argc==2 && [NSBundle.mainBundle.bundleIdentifier hasPrefix:@"local.bubu.lockcheck."], "requires a separate test bundle");
    scratch=[NSURL fileURLWithPath:@(argv[1]) isDirectory:YES];
    reported=[NSMutableDictionary dictionary]; submitted=[NSMutableDictionary dictionary];
    [NSTimeZone setDefaultTimeZone:[NSTimeZone timeZoneWithName:@"Asia/Shanghai"]];
    now=Local(8,23,59); IsolateSystem();
    [NSApplication.sharedApplication setActivationPolicy:NSApplicationActivationPolicyProhibited];
    originalPhoto=ArtURL(@"scenes",@"0-0");
    Check(SingleStill(originalPhoto),"release artwork is available");
    NSString *eight=@"2026-12-08", *nine=@"2026-12-09";
    Check(IsEditionDay(@"2026-12-01") && IsEditionDay(@"2026-12-31"), "both ends of December are included");
    Check(!IsEditionDay(@"2026-11-30") && !IsEditionDay(@"2026-12-00") && !IsEditionDay(@"2026-12-32")
        && !IsEditionDay(@"2027-01-01") && !IsEditionDay(@"2027-12-31"), "date range is December only");
    Check(SceneForDate(2027,1,1)==-1 && !LockFrame(NSScreen.mainScreen,@"2027-01-01"),
          "January cannot select a scene or reuse a previous edition's cached lock");
    NSUserDefaults *prefs=NSUserDefaults.standardUserDefaults;
    [prefs removePersistentDomainForName:NSBundle.mainBundle.bundleIdentifier];
    [prefs setInteger:LockContent forKey:@"selection"];
    noOriginal=YES;
    LockCheckApp *app=[LockCheckApp new];
    [app applicationDidFinishLaunching:[NSNotification notificationWithName:NSApplicationDidFinishLaunchingNotification object:NSApp]];
    Check(app.running && app.runningSelection==LockContent && !app.lastDay,"manual relaunch keeps a pending lock-only choice");
    Check(![prefs boolForKey:@"resumeDaily"],"manual launch does not enable login automatically");
    noOriginal=NO; [app refresh:nil];
    Check([app.lastDay isEqual:eight] && EveryScreenHas(reported,eight),"retry when the wallpaper service becomes ready");
    NSDictionary *dayEight=[reported copy], *backups=[app.originals copy];
    Check([app.midnightTimer.fireDate isEqualToDate:Local(9,0,0)],"timer is set for local midnight");

    now=Local(9,0,0); delayReadback=YES;
    [app.midnightTimer fire];
    Check(EveryScreenHas(submitted,nine) && EveryScreenHas(reported,eight),"rollover sends today's frame to each screen");
    Check(![app.lastDay isEqual:nine] && [app.unconfirmedLockDay isEqual:nine],"an accepted write alone cannot confirm the date");
    [app verifyLock:nil];
    Check(![app.lastDay isEqual:nine],"an old readback leaves the update pending");
    unsigned sent=writes; delayReadback=NO;
    [app refresh:nil];
    Check(writes>sent && EveryScreenHas(reported,nine) && [app.lastDay isEqual:nine],"retry actually replaces the 8th");
    sent=writes; [app refresh:nil]; Check(writes==sent,"no repeated writes after confirmation");

    [reported setDictionary:dayEight]; delayReadback=YES;
    [NSWorkspace.sharedWorkspace.notificationCenter postNotificationName:NSWorkspaceScreensDidWakeNotification object:nil];
    Check([app.unconfirmedLockDay isEqual:nine] && EveryScreenHas(submitted,nine),"display-only wake is handled immediately");
    sent=writes; [reported setDictionary:submitted]; delayReadback=NO;
    [app verifyLock:nil];
    Check([app.lastDay isEqual:nine] && writes==sent,"late acknowledgement is confirmed without an extra write");
    [reported setDictionary:dayEight]; [app refresh:nil];
    Check(EveryScreenHas(reported,nine),"same-day check repairs a system rollback to a managed older frame");

    [reported setDictionary:dayEight];
    rejectDisplay=DisplayKey(NSScreen.screens.lastObject);
    [NSWorkspace.sharedWorkspace.notificationCenter postNotificationName:NSWorkspaceDidWakeNotification object:nil];
    Check(app.hasScreenRefresh && [app.originals isEqual:backups],"transient failure preserves every original");
    for (NSURL *file in reported.allValues) Check(IsOurFrame(file),"one unavailable screen must not reset other displays");
    rejectDisplay=nil;
    [app refresh:nil];
    Check(EveryScreenHas(reported,nine),"next check repairs the returning screen");
    [reported setDictionary:dayEight];
    [NSWorkspace.sharedWorkspace.notificationCenter postNotificationName:NSWorkspaceSessionDidBecomeActiveNotification object:nil];
    Check(EveryScreenHas(reported,nine),"returning to the session repairs its lock background");

    now=Local(31,23,59); [app clockChanged:nil];
    Check(EveryScreenHas(reported,@"2026-12-31"), "December 31 is the last available lock");
    now=[now dateByAddingTimeInterval:60]; [app clockChanged:nil];
    Check(!app.lastDay && !app.originals.count && !app.layers.count && !app.applyButton.enabled,
          "January 1 ends the edition and disables application of the expired wallpaper");
    for (NSURL *file in reported.allValues)
        Check([file.URLByResolvingSymlinksInPath.path isEqual:originalPhoto.URLByResolvingSymlinksInPath.path],
              "expiry restores each original background");
    now=Local(9,12,0); [app clockChanged:nil];
    Check(EveryScreenHas(reported,nine), "returning to a December date resumes the saved choice");
    [app stop:nil]; sent=writes;
    [app clockChanged:nil]; [app verifyLock:nil];
    Check(!app.running && !app.midnightTimer && !app.originals.count && ![prefs integerForKey:@"selection"] && writes==sent,
          "stop cancels pending work and restores the originals");
    for (NSURL *file in reported.allValues)
        Check([file.URLByResolvingSymlinksInPath.path isEqual:originalPhoto.URLByResolvingSymlinksInPath.path],
              "the original background was restored");
    [prefs removePersistentDomainForName:NSBundle.mainBundle.bundleIdentifier];
    puts("PASS: December bounds, midnight 8->9, relaunch, wake, delayed writes, December 31 expiry and restore.");
    return 0;
} }
