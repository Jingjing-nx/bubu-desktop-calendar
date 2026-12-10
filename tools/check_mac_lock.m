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
    // Keep all test surfaces off the real desktop while retaining AppKit's ordered/hidden semantics.
    for(Class cls in @[PaperWindow.class,LeafPanel.class]) {
        SEL show=@selector(orderFrontRegardless),hide=@selector(orderOut:),visible=@selector(isVisible);
        class_addMethod(cls,show,imp_implementationWithBlock(^(NSWindow *w){objc_setAssociatedObject(w,show,@YES,OBJC_ASSOCIATION_RETAIN_NONATOMIC);}),method_getTypeEncoding(class_getInstanceMethod(NSWindow.class,show)));
        class_addMethod(cls,hide,imp_implementationWithBlock(^(NSWindow *w,id sender){objc_setAssociatedObject(w,show,nil,OBJC_ASSOCIATION_RETAIN_NONATOMIC);}),method_getTypeEncoding(class_getInstanceMethod(NSWindow.class,hide)));
        class_addMethod(cls,visible,imp_implementationWithBlock(^BOOL(NSWindow *w){return objc_getAssociatedObject(w,show)!=nil;}),method_getTypeEncoding(class_getInstanceMethod(NSWindow.class,visible)));
    }
}

@interface LockCheckApp : App @end
@implementation LockCheckApp
- (void)show:(id)sender {}
@end

static NSButton *NavigationButton(App *app,int action) {
    for(AlmanacPanel *p in app.datePanels.allValues)for(NSView *v in p.contentView.subviews)
        if([v isKindOfClass:AlmanacButton.class] && v.tag==action)return (NSButton *)v;
    return nil;
}

static void TapDate(App *app,int action) {
    NSButton *b=NavigationButton(app,action);Check(b && b.enabled,"enabled native date target exists");
    [b performClick:nil];
}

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
    // A failure on either display must not hold yesterday's desktop on both.
    now=Local(8,23,58);
    [prefs setBool:YES forKey:@"explained"];
    for (NSButton *button in app.choices)
        button.state=(button.tag & (DesktopContent|LockContent)) ? NSControlStateValueOn : NSControlStateValueOff;
    rejectDisplay=DisplayKey(NSScreen.screens.lastObject);
    [app apply:nil];
    Check(app.running && [prefs integerForKey:@"selection"]==(DesktopContent|LockContent) && !app.lastDay,
          "first partial apply retains and arms both requested channels");
    for (NSScreen *screen in NSScreen.screens)
        Check([app.layers[DisplayKey(screen)].source isEqual:eight],"desktop applied even during first lock failure");
    NSDictionary *windows=[app.layers copy];
    now=Local(9,0,2); [app clockChanged:nil];
    for (NSScreen *screen in NSScreen.screens) {
        NSString *key=DisplayKey(screen);
        Check([app.layers[key].source isEqual:nine] && app.layers[key]==windows[key],
              "each desktop advances in place even when a lock write fails");
        if (![key isEqual:rejectDisplay]) Check([reported[key] isEqual:LockFrameURL(nine,LockFrameSize(screen))],
                                                "other displays can apply their locks independently");
    }
    sent=writes; [app refresh:nil];
    Check(writes==sent,"only the failing screen retries");
    rejectDisplay=nil; [app refresh:nil];
    Check(EveryScreenHas(reported,nine) && [app.lastDay isEqual:nine],"failed screen catches up");
    sent=writes;TapDate(app,18);Check(app.browse.selected==18,"month click selects the 18th");
    for(PaperWindow *layer in app.layers.allValues)Check(((PictureView *)layer.contentView).browsedLeaf==LeafPicture(@"2026-12-18"),"each desktop displays the selected printed leaf");
    TapDate(app,NavPrevious);Check(app.browse.selected==17,"previous");TapDate(app,NavNext);Check(app.browse.selected==18,"next");
    TapDate(app,31);Check(!NavigationButton(app,NavNext).enabled,"end of December");TapDate(app,1);Check(!NavigationButton(app,NavPrevious).enabled,"start of December");
    TapDate(app,NavToday);Check(app.browse.selected==9 && !NavigationButton(app,NavToday),"return to today");
    TapDate(app,20);[app refresh:nil];Check(app.browse.selected==20 && writes==sent && EveryScreenHas(reported,nine),"same-day checks preserve browsing and lock");
    now=Local(10,0,1);[app clockChanged:nil];Check(app.browse.selected==10 && EveryScreenHas(reported,@"2026-12-10"),"midnight resets a manual selection");
    now=Local(9,12,0);[app clockChanged:nil];
    NSURL *alternative=ArtURL(@"scenes",@"1-0");
    for (NSScreen *screen in NSScreen.screens) reported[DisplayKey(screen)]=alternative;
    [app refresh:nil];
    Check(EveryScreenHas(reported,nine),"a foreign wallpaper after success is detected and repaired");
    NSURL *missing=LockFrameURL(nine,LockFrameSize(NSScreen.mainScreen));
    Check([NSFileManager.defaultManager removeItemAtURL:missing error:nil],"remove scratch cached frame");
    [app refresh:nil];
    Check([missing checkResourceIsReachableAndReturnError:nil] && [app.lastDay isEqual:nine],
          "a purged frame is regenerated even when the system still reports its path");
    [app stop:nil];
    for (NSScreen *screen in NSScreen.screens)
        Check([reported[DisplayKey(screen)].URLByResolvingSymlinksInPath.path isEqual:alternative.URLByResolvingSymlinksInPath.path],
              "stop restores the latest user-selected background");
    [prefs setInteger:LockContent forKey:@"selection"];
    [prefs setBool:YES forKey:@"loginChoice"]; [prefs setBool:NO forKey:@"resumeDaily"];
    LockCheckApp *reopened=[LockCheckApp new];
    [reopened applicationDidFinishLaunching:[NSNotification notificationWithName:NSApplicationDidFinishLaunchingNotification object:NSApp]];
    Check(reopened.running && [prefs boolForKey:@"resumeDaily"],"manual launch repairs a previously unavailable login path");
    NSURL *agent=[scratch URLByAppendingPathComponent:@"LaunchAgents/local.wallcalendar.sample2027.daily.plist"];
    Check([[[NSDictionary dictionaryWithContentsOfURL:agent][@"ProgramArguments"] firstObject] isEqual:NSBundle.mainBundle.executablePath],
          "login item targets the current application location");
    [reopened stop:nil];
    for(NSButton *button in reopened.choices)button.state=button.tag==CalendarContent?NSControlStateValueOn:NSControlStateValueOff;
    [reopened apply:nil];NSRect saved=reopened.leafPanel.frame;sent=writes;
    TapDate(reopened,NavPicker);TapDate(reopened,22);TapDate(reopened,NavPrevious);
    Check(reopened.browse.selected==21 && ((LeafView *)reopened.leafPanel.contentView).browsedLeaf==LeafPicture(@"2026-12-21"),"independent month and arrows select the artwork");
    Check(NSEqualRects(saved,reopened.leafPanel.frame) && !reopened.datePickerOpen && writes==sent,"browsing keeps placement and personal wallpaper");
    TapDate(reopened,NavToday);Check(!((LeafView *)reopened.leafPanel.contentView).browsedLeaf,"independent leaf returns to today");
    [reopened stop:nil];Check(!reopened.datePanels.count,"stop removes clickable surfaces");
    [prefs removePersistentDomainForName:NSBundle.mainBundle.bundleIdentifier];
    puts("PASS: December bounds, midnight 8->9, relaunch, wake, delayed writes, December 31 expiry and restore; independent channels, first failure, foreign background and in-place retries.");
    return 0;
} }
