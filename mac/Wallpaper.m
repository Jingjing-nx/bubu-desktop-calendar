#import <Cocoa/Cocoa.h>
#import <ImageIO/ImageIO.h>
#include <unistd.h>
#include "desktop_layout.h"
#include "../shared/desktop_paper.h"
#include "../shared/lock_scene.h"

#include "../shared/display_selection.h"

static NSString *const SnapshotKey = @"OriginalDesktopByDisplay";
static NSString *const DateRangeMessage = @"本版收录 2026 年 12 月 1 日至 31 日。当前电脑日期超出范围，已暂停翻页。";
_Static_assert(sizeof LockRotation == 31, "The December release requires exactly 31 lock scenes in its rotation.");

static NSString *TodayKey(void) {
    NSDateFormatter *date = [NSDateFormatter new];
    date.locale = [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
    date.calendar = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
    date.timeZone = [NSTimeZone localTimeZone];
    date.dateFormat = @"yyyy-MM-dd";
    return [date stringFromDate:NSDate.date];
}

static NSURL *ArtURL(NSString *channel, NSString *day) {
    NSURL *root = [NSBundle.mainBundle.resourceURL URLByAppendingPathComponent:@"art"];
    return [[root URLByAppendingPathComponent:channel] URLByAppendingPathComponent:[day stringByAppendingPathExtension:@"jpg"]];
}

static int LockScene(NSString *day) {
    if (day.length != 10 || ![day hasPrefix:@"2026-12-"]) return -1;
    unichar tens = [day characterAtIndex:8], ones = [day characterAtIndex:9];
    if (tens < '0' || tens > '3' || ones < '0' || ones > '9') return -1;
    return SceneForDate(2026, 12, 10 * (tens - '0') + ones - '0');
}

static BOOL IsEditionDay(NSString *day) {
    return LockScene(day) >= 0;
}

static CGImageRef ReadArt(NSURL *url) {
    CGImageSourceRef source = CGImageSourceCreateWithURL((__bridge CFURLRef)url, NULL);
    if (!source) return NULL;
    CGImageRef image = CGImageSourceCreateImageAtIndex(source, 0, NULL);
    CFRelease(source);
    return image;
}

static NSImage *ComposePicture(NSURL *baseURL, NSURL *url, int width, int height,
                               int sheetWidth, int sheetHeight, const ImagePatch *areas, size_t count) {
    CGImageRef base = ReadArt(baseURL);
    CGImageRef sheet = ReadArt(url);
    NSImage *result = nil;
    if (base && sheet && CGImageGetWidth(base)==(size_t)width && CGImageGetHeight(base)==(size_t)height &&
        CGImageGetWidth(sheet)==(size_t)sheetWidth && CGImageGetHeight(sheet)==(size_t)sheetHeight) {
        CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGContextRef ctx = CGBitmapContextCreate(NULL, width, height, 8, 0, space, kCGImageAlphaNoneSkipLast);
        CGColorSpaceRelease(space);
        if (ctx) {
            CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
            CGContextDrawImage(ctx, CGRectMake(0,0,width,height), base);
            BOOL complete = YES;
            for (size_t i=0; i<count; i++) {
                ImagePatch r = areas[i];
                CGImageRef piece = CGImageCreateWithImageInRect(sheet, CGRectMake(r.sx,r.sy,r.sw,r.sh));
                if (!piece) { complete = NO; break; }
                CGContextSetInterpolationQuality(ctx,(r.sw==r.w && r.sh==r.h)?kCGInterpolationNone:kCGInterpolationHigh);
                CGContextDrawImage(ctx, CGRectMake(r.x,height-r.y-r.h,r.w,r.h),piece);
                CGImageRelease(piece);
            }
            if (complete) {
                CGImageRef render = CGBitmapContextCreateImage(ctx);
                if (render) {
                    result = [[NSImage alloc] initWithCGImage:render size:NSMakeSize(width,height)];
                    CGImageRelease(render);
                }
            }
            CGContextRelease(ctx);
        }
    }
    if (base) CGImageRelease(base);
    if (sheet) CGImageRelease(sheet);
    return result;
}

static NSImage *DesktopPicture(NSString *day) {
    static NSString *cachedDay;
    static NSImage *cachedImage;
    if ([cachedDay isEqual:day]) return cachedImage;
    enum { count = sizeof(DesktopRegions)/sizeof(DesktopRegions[0]) };
    ImagePatch pieces[count];
    for (int i=0;i<count;i++) {
        DesktopRegion r = DesktopRegions[i];
        pieces[i] = (ImagePatch){r.sx,r.sy,r.width,r.height,r.x,r.y,r.width,r.height};
    }
    NSURL *tiles = ArtURL(@"desktop",day);
    NSURL *base = [tiles.URLByDeletingLastPathComponent URLByAppendingPathComponent:@"background.png"];
    NSImage *frame = ComposePicture(base,tiles,DesktopWidth,DesktopHeight,SheetWidth,SheetHeight,pieces,count);
    if (frame) { cachedDay = [day copy]; cachedImage = frame; }
    return frame;
}

static NSImage *LockPicture(NSString *day, NSSize screen) {
    static NSString *dates[2];
    static NSImage *frames[2];
    int aspect=LockAspect(screen.width,screen.height);
    if ([dates[aspect] isEqual:day]) return frames[aspect];
    int scene=LockScene(day);
    if (scene<0) return nil;
    NSURL *base=ArtURL(@"scenes",[NSString stringWithFormat:@"%d-%d",scene,aspect]);
    NSImage *frame=ComposePicture(base,ArtURL(@"lock",day),3200,aspect?2000:1800,
                                  LockSheetWidth,LockSheetHeight,LockAreas[scene][aspect],LockPatchCount);
    if (frame) { dates[aspect]=[day copy]; frames[aspect]=frame; }
    return frame;
}

static NSString *DisplayKey(NSScreen *screen) {
    CGDirectDisplayID display = [screen.deviceDescription[@"NSScreenNumber"] unsignedIntValue];
    CFUUIDRef uuid = CGDisplayCreateUUIDFromDisplayID(display);
    if (!uuid) return [NSString stringWithFormat:@"%u", display];
    NSString *key = CFBridgingRelease(CFUUIDCreateString(NULL, uuid));
    CFRelease(uuid);
    return key;
}

#include "LeafWidget.h"

static BOOL SingleStill(NSURL *url) {
    if (!url.isFileURL) return NO;
    CGImageSourceRef source = CGImageSourceCreateWithURL((__bridge CFURLRef)url, NULL);
    if (!source) return NO;
    BOOL result = CGImageSourceGetCount(source) == 1;
    CFRelease(source);
    return result;
}

static NSRect FittedRect(NSSize src, NSRect bounds, NSImageScaling scale, BOOL crop) {
    if (scale == NSImageScaleAxesIndependently) return bounds;
    CGFloat w = bounds.size.width / src.width, h = bounds.size.height / src.height;
    CGFloat ratio = crop ? MAX(w,h) : MIN(w,h);
    if (scale == NSImageScaleNone) ratio = 1;
    if (scale == NSImageScaleProportionallyDown) ratio = MIN(1, ratio);
    NSSize s = NSMakeSize(src.width * ratio, src.height * ratio);
    return NSMakeRect(NSMidX(bounds)-s.width/2, NSMidY(bounds)-s.height/2, s.width, s.height);
}

static BOOL DrawDesktopPaper(NSImage *image, NSRect bounds, NSSize pixels) {
    int width=(int)round(pixels.width),height=(int)round(pixels.height);
    if (!image || width<=0 || height<=0) return NO;
    [NSColor.whiteColor setFill]; NSRectFill(bounds);
    PaperLayout layout=LayoutDesktopPaper(width,height);
    CGFloat dx=NSWidth(bounds)/width,dy=NSHeight(bounds)/height;
    [NSGraphicsContext currentContext].imageInterpolation=NSImageInterpolationHigh;
    for (int i=0;i<layout.count;i++) {
        PaperSlice r=layout.slices[i];
        NSRect source=NSMakeRect(r.sx,DesktopHeight-r.sy-r.sh,r.sw,r.sh);
        NSRect dest=NSMakeRect(NSMinX(bounds)+r.x*dx,NSMaxY(bounds)-(r.y+r.h)*dy,r.w*dx,r.h*dy);
        [image drawInRect:dest fromRect:source operation:NSCompositingOperationSourceOver fraction:1];
    }
    return YES;
}

static NSImage *DesktopPreview(NSString *day,NSScreen *screen) {
    NSImage *source=DesktopPicture(day);
    NSSize size=screen.frame.size;
    if (!source || size.width<=0 || size.height<=0) return nil;
    return [NSImage imageWithSize:size flipped:NO drawingHandler:^BOOL(NSRect bounds) {
        return DrawDesktopPaper(source,bounds,size);
    }];
}

@interface PictureView : NSView
@property (strong) NSImage *picture;
@property (copy) NSDictionary *options;
@property BOOL calendarDesktop;
@end

@interface SettingsBackground : NSView @end
@implementation SettingsBackground
- (BOOL)isOpaque { return YES; }
- (void)drawRect:(NSRect)rect { [NSColor.windowBackgroundColor setFill]; NSRectFill(rect); }
@end
@implementation PictureView
- (void)drawRect:(NSRect)dirtyRect {
    if (self.calendarDesktop) {
        DrawDesktopPaper(self.picture,self.bounds,[self convertRectToBacking:self.bounds].size);
        return;
    }
    NSColor *bg = self.options[NSWorkspaceDesktopImageFillColorKey] ?: [NSColor colorWithSRGBRed:.08 green:.09 blue:.10 alpha:1];
    [bg setFill]; NSRectFill(self.bounds);
    if (!self.picture || self.picture.size.width <= 0 || self.picture.size.height <= 0) return;
    NSNumber *style = self.options[NSWorkspaceDesktopImageScalingKey];
    NSRect fit = FittedRect(self.picture.size, self.bounds, style ? style.integerValue : NSImageScaleProportionallyUpOrDown,
                            [self.options[NSWorkspaceDesktopImageAllowClippingKey] boolValue]);
    [NSGraphicsContext currentContext].imageInterpolation = NSImageInterpolationHigh;
    [self.picture drawInRect:fit fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1];
}
@end

@interface PaperWindow : NSWindow @end
@implementation PaperWindow
- (BOOL)canBecomeKeyWindow { return NO; }
- (BOOL)canBecomeMainWindow { return NO; }
@end

static NSWindow *DesktopLayer(NSScreen *screen, NSImage *image, NSDictionary *options, BOOL calendarDesktop) {
    NSWindow *w = [[PaperWindow alloc] initWithContentRect:screen.frame styleMask:NSWindowStyleMaskBorderless
                                                 backing:NSBackingStoreBuffered defer:NO];
    w.releasedWhenClosed = NO;
    w.level = CGWindowLevelForKey(kCGDesktopWindowLevelKey) + 1;
    w.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorStationary | NSWindowCollectionBehaviorIgnoresCycle;
    w.ignoresMouseEvents = YES; w.hasShadow = NO; w.hidesOnDeactivate = NO; w.excludedFromWindowsMenu = YES;
    PictureView *view = [[PictureView alloc] initWithFrame:(NSRect){NSZeroPoint, screen.frame.size}];
    view.picture = image; view.options = options; view.calendarDesktop=calendarDesktop; w.contentView = view;
    return w;
}

static NSURL *FramesFolder(void) {
    NSURL *support = [NSFileManager.defaultManager URLsForDirectory:NSApplicationSupportDirectory inDomains:NSUserDomainMask].firstObject;
    return [support URLByAppendingPathComponent:@"WallCalendar2027-Sample/Frames" isDirectory:YES];
}

static BOOL SetDailyLogin(BOOL enabled) {
    NSFileManager *fm = NSFileManager.defaultManager;
    NSURL *library = [fm URLsForDirectory:NSLibraryDirectory inDomains:NSUserDomainMask].firstObject;
    NSURL *agents = [library URLByAppendingPathComponent:@"LaunchAgents" isDirectory:YES];
    NSString *label = @"local.wallcalendar.sample2027.daily";
    NSURL *file = [agents URLByAppendingPathComponent:[label stringByAppendingPathExtension:@"plist"]];
    if ([fm fileExistsAtPath:file.path] && ![[NSDictionary dictionaryWithContentsOfURL:file][@"Label"] isEqual:label]) return NO;
    if (!enabled) return ![fm fileExistsAtPath:file.path] || [fm removeItemAtURL:file error:nil];
    NSBundle *bundle = NSBundle.mainBundle;
    NSNumber *readOnly=nil;
    if (![bundle.bundleURL getResourceValue:&readOnly forKey:NSURLVolumeIsReadOnlyKey error:nil] || readOnly.boolValue ||
        [bundle.bundlePath containsString:@"/AppTranslocation/"] || !bundle.executablePath) return NO;
    NSDictionary *job = @{@"Label":label, @"ProgramArguments":@[bundle.executablePath,@"--daily-login"],
                          @"RunAtLoad":@YES, @"LimitLoadToSessionType":@"Aqua"};
    return [fm createDirectoryAtURL:agents withIntermediateDirectories:YES attributes:nil error:nil] &&
           [job writeToURL:file atomically:YES];
}

// Leave any extra files a user put in the support directory alone.
static BOOL ClearSampleFrames(void) {
    NSFileManager *fm = NSFileManager.defaultManager;
    NSURL *frames = FramesFolder(), *support = frames.URLByDeletingLastPathComponent;
    if (![fm fileExistsAtPath:frames.path]) return YES;
    for (NSURL *folder in @[support, frames]) {
        NSNumber *link = nil;
        if (![folder getResourceValue:&link forKey:NSURLIsSymbolicLinkKey error:nil] || link.boolValue) return NO;
    }
    NSArray<NSURL *> *files = [fm contentsOfDirectoryAtURL:frames includingPropertiesForKeys:@[NSURLIsRegularFileKey]
                                                   options:0 error:nil];
    if (!files) return NO;
    NSMutableSet<NSString *> *inUse = [NSMutableSet set];
    for (NSScreen *screen in NSScreen.screens) {
        NSURL *current = [NSWorkspace.sharedWorkspace desktopImageURLForScreen:screen];
        if (current.isFileURL) [inUse addObject:current.URLByResolvingSymlinksInPath.path];
    }
    NSPredicate *generated = [NSPredicate predicateWithFormat:@"SELF MATCHES %@",
        @"(?:scene[2-5]?-)?(?:2027-[0-9]{2}|2026-12)-[0-9]{2}-[0-9]+x[0-9]+\\.jpg"];
    BOOL ok = YES;
    for (NSURL *url in files) {
        NSNumber *regular = nil;
        if ([generated evaluateWithObject:url.lastPathComponent] && ![inUse containsObject:url.URLByResolvingSymlinksInPath.path] &&
            [url getResourceValue:&regular forKey:NSURLIsRegularFileKey error:nil] && regular.boolValue &&
            ![fm removeItemAtURL:url error:nil]) ok = NO;
    }
    rmdir(frames.fileSystemRepresentation);
    rmdir(support.fileSystemRepresentation);
    return ok;
}

static BOOL DrawLockScene(CGContextRef ctx,CGRect bounds,NSImage *image,int scene,int aspect) {
    CGImageRef source=[image CGImageForProposedRect:NULL context:nil hints:nil];
    int w=(int)round(bounds.size.width),h=(int)round(bounds.size.height);
    if (!ctx || !source || scene<0 || w<1 || h<1) return NO;
    LockFrameLayout layout=LockLayout(w,h,aspect);
    CGContextSaveGState(ctx);
    CGContextTranslateCTM(ctx,bounds.origin.x,bounds.origin.y);
    CGContextScaleCTM(ctx,bounds.size.width/w,bounds.size.height/h);
    CGContextSetInterpolationQuality(ctx,kCGInterpolationHigh);
    CGColorSpaceRef space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    BOOL ok=YES;
    for (int i=0;i<4 && ok;i++) {
        LockRect r=layout.edge[i];
        if (!r.w || !r.h) continue;
        int length=i<2?r.h:r.w;
        size_t sw=i<2?1:(size_t)length,sh=i<2?(size_t)length:1;
        NSMutableData *pixels=[NSMutableData dataWithLength:3*(NSUInteger)length];
        unsigned char *pixel=pixels.mutableBytes;
        for(int k=0;k<length;k++) LockBandColor(LockEdgeColors[scene][aspect][i],k,length,pixel+3*k);
        CGDataProviderRef data=CGDataProviderCreateWithCFData((__bridge CFDataRef)pixels);
        CGImageRef strip=data?CGImageCreate(sw,sh,8,24,3*sw,space,(CGBitmapInfo)kCGImageAlphaNone,data,NULL,false,kCGRenderingIntentDefault):NULL;
        if (strip) {CGContextDrawImage(ctx,CGRectMake(r.x,h-r.y-r.h,r.w,r.h),strip); CGImageRelease(strip);}
        else ok=NO;
        if (data) CGDataProviderRelease(data);
    }
    LockRect r=layout.scene;
    if (ok) CGContextDrawImage(ctx,CGRectMake(r.x,h-r.y-r.h,r.w,r.h),source);
    CGColorSpaceRelease(space);
    CGContextRestoreGState(ctx);
    return ok;
}

static NSImage *LockPreview(NSString *day,NSSize size) {
    NSImage *image=LockPicture(day,size);
    int scene=LockScene(day),aspect=LockAspect(size.width,size.height);
    if (!image || scene<0 || size.width<1 || size.height<1) return nil;
    return [NSImage imageWithSize:size flipped:NO drawingHandler:^BOOL(NSRect bounds) {
        return DrawLockScene(NSGraphicsContext.currentContext.CGContext,bounds,image,scene,aspect);
    }];
}

static BOOL ValidLockFrame(NSURL *file,int width,int height) {
    NSData *bytes=[NSData dataWithContentsOfURL:file options:NSDataReadingMappedIfSafe error:nil];
    const unsigned char *p=bytes.bytes;
    if (bytes.length<4 || p[0]!=255 || p[1]!=216 || p[bytes.length-2]!=255 || p[bytes.length-1]!=217) return NO;
    CGImageSourceRef src=CGImageSourceCreateWithData((__bridge CFDataRef)bytes,NULL);
    if (!src) return NO;
    NSDictionary *info=CFBridgingRelease(CGImageSourceCopyPropertiesAtIndex(src,0,NULL));
    BOOL ok=[info[(__bridge NSString *)kCGImagePropertyPixelWidth] intValue]==width &&
            [info[(__bridge NSString *)kCGImagePropertyPixelHeight] intValue]==height &&
            CGImageSourceGetStatus(src)==kCGImageStatusComplete;
    CFRelease(src); return ok;
}

static NSSize LockFrameSize(NSScreen *screen) {
    NSSize size = screen.frame.size;
    CGFloat factor = MIN(screen.backingScaleFactor, 3840 / MAX(size.width, size.height));
    return NSMakeSize(MAX(1,round(size.width*factor)), MAX(1,round(size.height*factor)));
}

static NSURL *LockFrameURL(NSString *day, NSSize pixels) {
    NSString *name = [NSString stringWithFormat:@"scene5-%@-%dx%d.jpg", day, (int)pixels.width, (int)pixels.height];
    return [FramesFolder() URLByAppendingPathComponent:name];
}

static BOOL IsOurFrame(NSURL *url) {
    return url.isFileURL && [url.URLByDeletingLastPathComponent.URLByResolvingSymlinksInPath.path
        isEqual:FramesFolder().URLByResolvingSymlinksInPath.path];
}

static NSURL *LockFrame(NSScreen *screen, NSString *day) {
    if (!IsEditionDay(day)) return nil;
    NSSize size=screen.frame.size, pixels=LockFrameSize(screen);
    int width=(int)pixels.width, height=(int)pixels.height;
    NSURL *file=LockFrameURL(day,pixels), *folder=file.URLByDeletingLastPathComponent;
    if (ValidLockFrame(file,width,height)) return file;
    NSImage *image=LockPicture(day,size);
    if (!image) return nil;
    if (![NSFileManager.defaultManager createDirectoryAtURL:folder withIntermediateDirectories:YES attributes:nil error:nil]) return nil;
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef ctx = CGBitmapContextCreate(NULL,width,height,8,0,space,kCGImageAlphaNoneSkipLast);
    CGColorSpaceRelease(space);
    if (!ctx) return nil;
    BOOL drawn=DrawLockScene(ctx,CGRectMake(0,0,width,height),image,LockScene(day),LockAspect(size.width,size.height));
    CGImageRef result = drawn?CGBitmapContextCreateImage(ctx):NULL;
    CGContextRelease(ctx);
    if (!result) return nil;
    NSMutableData *bytes = [NSMutableData data];
    CGImageDestinationRef dst = CGImageDestinationCreateWithData((__bridge CFMutableDataRef)bytes,CFSTR("public.jpeg"),1,NULL);
    BOOL ok = NO;
    if (dst) {
        CGImageDestinationAddImage(dst,result,(__bridge CFDictionaryRef)@{(__bridge NSString *)kCGImageDestinationLossyCompressionQuality:@.93});
        ok = CGImageDestinationFinalize(dst);
        CFRelease(dst);
    }
    CGImageRelease(result);
    return ok && [bytes writeToURL:file options:NSDataWritingAtomic error:nil] ? file : nil;
}

static NSDictionary *SavedOptions(NSDictionary *record) {
    NSSet *classes = [NSSet setWithObjects:NSDictionary.class, NSString.class, NSNumber.class, NSColor.class, nil];
    NSData *data = record[@"options"];
    return data ? [NSKeyedUnarchiver unarchivedObjectOfClasses:classes fromData:data error:nil] : @{};
}

@interface App : NSObject <NSApplicationDelegate,NSWindowDelegate>
@property (strong) NSWindow *window;
@property (strong) NSArray<NSButton *> *choices;
@property (strong) NSButton *loginChoice;
@property (strong) NSTextField *status;
@property (strong) NSArray<NSImageView *> *previews;
@property (strong) NSButton *applyButton;
@property (strong) LeafPanel *leafPanel;
@property (strong) NSArray<NSWindow *> *layers;
@property (strong) NSStatusItem *item;
@property (strong) NSMutableDictionary *originals;
@property (copy) NSString *lastDay;
@property (copy) NSString *unconfirmedLockDay;
@property (strong) NSTimer *midnightTimer;
@property (copy) NSString *previewDay;
@property NSInteger runningSelection;
@property BOOL running, hasScreenRefresh, uninstalling;
@end

@implementation App
- (void)hideLeaf {
    [self.leafPanel orderOut:nil]; self.leafPanel=nil;
}
- (void)showLeaf:(NSImage *)leaf day:(NSString *)day {
    if (!self.leafPanel) self.leafPanel=NewLeafPanel();
    LeafView *view=(LeafView *)self.leafPanel.contentView;
    self.leafPanel.title=[NSString stringWithFormat:@"%@ · 卜卜桌面万年历",day];
    view.accessibilityLabel=[NSString stringWithFormat:@"%@ 的卜卜万年历，拖动中间可以换位置，拖动一个角可以放大或缩小",day];
    view.leaf=leaf; [view placeOnSavedScreen]; view.needsDisplay=YES;
    if (!self.leafPanel.visible) [self.leafPanel orderFrontRegardless];
}
- (void)storeOriginals {
    NSUserDefaults *prefs = NSUserDefaults.standardUserDefaults;
    [prefs setObject:self.originals forKey:SnapshotKey];
    [prefs synchronize];
}
- (BOOL)restoreConnected {
    NSWorkspace *ws = NSWorkspace.sharedWorkspace;
    BOOL ok = YES;
    for (NSScreen *screen in NSScreen.screens) {
        NSString *key = DisplayKey(screen);
        NSDictionary *record = self.originals[key];
        if (!record) continue;
        NSURL *current = [ws desktopImageURLForScreen:screen];
        if (!current) { ok = NO; continue; }
        if (IsOurFrame(current)) {
            NSURL *url = [NSURL fileURLWithPath:record[@"path"]];
            if (![url checkResourceIsReachableAndReturnError:nil] ||
                ![ws setDesktopImageURL:url forScreen:screen options:SavedOptions(record) ?: @{} error:nil]) { ok = NO; continue; }
        }
        [self.originals removeObjectForKey:key];
    }
    [self storeOriginals];
    return ok;
}
- (BOOL)restore {
    BOOL ok=[self restoreConnected];
    for (NSWindow *w in self.layers) [w orderOut:nil];
    self.layers = @[];
    return ok && self.originals.count == 0;
}
- (NSString *)applyWallpapers:(NSInteger)selection day:(NSString *)day {
    BOOL desktop=(selection & DesktopContent)!=0, lock=(selection & LockContent)!=0;
    NSImage *a = desktop ? DesktopPicture(day) : nil;
    if (desktop && !a) return @"未能读取今天的桌面壁纸。";
    NSWorkspace *ws = NSWorkspace.sharedWorkspace;
    NSMutableArray *next = [NSMutableArray array], *frames = [NSMutableArray array];
    NSMutableDictionary *backup = [self.originals mutableCopy];
    NSArray<NSScreen *> *screens = NSScreen.screens;
    if (!screens.count) return @"请连接显示器后重试。";
    for (NSScreen *screen in screens) {
        NSString *key = DisplayKey(screen);
        NSImage *visible = a; NSDictionary *options = @{};
        if (lock) {
            NSURL *current = [ws desktopImageURLForScreen:screen];
            BOOL ours = IsOurFrame(current);
            // On wake the wallpaper service may not answer yet. Preserve the existing backup.
            if (!backup[key] || (current && !ours)) {
                if (ours || !SingleStill(current)) return @"此屏幕的原壁纸无法按静态原图还原。请先在系统设置中选一张静态照片，再试锁屏。";
                NSDictionary *oldOptions = [ws desktopImageOptionsForScreen:screen] ?: @{};
                NSData *data = [NSKeyedArchiver archivedDataWithRootObject:oldOptions requiringSecureCoding:YES error:nil];
                if (!data) return @"原桌面设置无法保存，请先选用静态照片。";
                backup[key] = @{@"path":current.path, @"options":data};
            }
            if (!desktop) {
                visible = [[NSImage alloc] initWithContentsOfFile:backup[key][@"path"]];
                options = SavedOptions(backup[key]);
                if (!visible || !options) return @"无法完整保留原来的静态桌面。";
            }
            NSURL *frame = LockFrame(screen,day);
            if (!frame) return @"锁屏图片生成失败，请检查素材和磁盘空间。";
            [frames addObject:frame];
        }
        [next addObject:DesktopLayer(screen,visible,options,desktop)];
    }
    if (!lock && self.originals.count && ![self restoreConnected]) return @"当前显示器的原桌面恢复失败，请检查原图后再试。";
    if (lock) {
        self.originals = backup;
        [self storeOriginals];
        for (NSUInteger i=0;i<screens.count;i++) {
            NSError *error = nil;
            if (![ws setDesktopImageURL:frames[i] forScreen:screens[i]
                 options:@{NSWorkspaceDesktopImageScalingKey:@(NSImageScaleProportionallyUpOrDown),
                           NSWorkspaceDesktopImageAllowClippingKey:@NO} error:&error]) {
                // An existing daily lock stays active on the other screens while this one retries.
                if (!(self.runningSelection & LockContent)) [self restoreConnected];
                return error.localizedDescription ?: @"系统未接受这张图片。";
            }
        }
    }
    for (NSWindow *w in self.layers) [w orderOut:nil];
    self.layers = next;
    for (NSWindow *w in next) [w orderFrontRegardless];
    return nil;
}
- (NSInteger)selection {
    NSInteger selected=0;
    for (NSButton *choice in self.choices) {
        if (choice.state==NSControlStateValueOn) selected |= choice.tag;
    }
    return NormalizeDisplaySelection(selected);
}
- (NSString *)applySelection:(NSInteger)selection day:(NSString *)day {
    if (!IsEditionDay(day)) return DateRangeMessage;
    if (!NSScreen.screens.count) return @"请连接显示器后重试。";
    NSImage *leaf = (selection & CalendarContent) ? LeafPicture(day) : nil;
    if ((selection & CalendarContent) && !leaf) return @"未能读取今天的万年历。";
    if (selection & (DesktopContent | LockContent)) {
        NSString *error=[self applyWallpapers:selection day:day];
        if (error) return error;
    } else if ((self.layers.count || self.originals.count) && ![self restore]) {
        for (NSScreen *screen in NSScreen.screens)
            if (self.originals[DisplayKey(screen)]) return @"请先还原之前使用的锁屏背景，再试一次。";
    }
    if (leaf) [self showLeaf:leaf day:day];
    else [self hideLeaf];
    return nil;
}
- (void)preview:(id)sender {
    NSInteger selection=self.selection;
    NSButton *calendar=(NSButton *)[self.window.contentView viewWithTag:CalendarContent];
    calendar.enabled=(selection & DesktopContent)==0;
    if (!calendar.enabled) calendar.state=NSControlStateValueOff;
    NSString *day=TodayKey();
    self.previewDay=day;
    BOOL available=IsEditionDay(day);
    for (NSUInteger i=0;i<self.previews.count;i++) {
        NSInteger feature=1<<i;
        NSImageView *view=self.previews[i];
        BOOL visible=!selection || (selection & feature);
        view.superview.hidden=!visible;
        view.alphaValue=selection?1:.55;
        if (!visible || !available) view.image=nil;
        else if (feature==DesktopContent) view.image=DesktopPreview(day,self.window.screen ?: NSScreen.mainScreen);
        else if (feature==LockContent) view.image=LockPreview(day,(self.window.screen ?: NSScreen.mainScreen).frame.size);
        else view.image=LeafPicture(day);
    }
    self.loginChoice.enabled=selection!=0 && available;
    self.applyButton.enabled=selection==0 || available;
    if (!available) self.status.stringValue=DateRangeMessage;
    else if (!selection) self.status.stringValue=self.running?@"点「应用选择」会停止使用。":@"勾选想用的内容，再点「应用选择」。";
    else if (selection & DesktopContent) self.status.stringValue=@"桌面壁纸右下角自带万年历，每天自动翻页。";
    else if (selection & CalendarContent) self.status.stringValue=@"拖动万年历换位置，拖动一个角可以放大或缩小。松手后自动保存。";
    else self.status.stringValue=@"勾选的内容会跟随电脑日期，每天自动更新。";
}
- (void)apply:(id)sender {
    if (self.uninstalling) return;
    NSInteger selection=self.selection;
    if (!selection) { [self stop:nil]; return; }
    NSString *day=TodayKey();
    if ((selection & LockContent) && ![NSUserDefaults.standardUserDefaults boolForKey:@"explained"] && IsEditionDay(day)) {
        NSAlert *alert = [NSAlert new];
        alert.messageText = @"启用每日锁屏";
        alert.informativeText = @"四款卜卜场景会按日期轮换。应用在图标下显示桌面图。「停止使用」会恢复已保存的静态背景。";
        [alert addButtonWithTitle:@"开始使用"]; [alert addButtonWithTitle:@"取消"];
        if ([alert runModal] != NSAlertFirstButtonReturn) return;
        [NSUserDefaults.standardUserDefaults setBool:YES forKey:@"explained"];
    }
    NSString *error = [self applySelection:selection day:day];
    if (error) { self.status.stringValue=error; return; }
    self.running=YES; self.runningSelection=selection; self.hasScreenRefresh=NO;
    [self scheduleMidnight];
    [self recordSubmissionForDay:day];
    NSUserDefaults *prefs=NSUserDefaults.standardUserDefaults;
    [prefs setInteger:selection forKey:@"selection"];
    BOOL resume=self.loginChoice.state==NSControlStateValueOn;
    BOOL saved=SetDailyLogin(resume);
    [prefs setBool:resume && saved forKey:@"resumeDaily"];
    [prefs setBool:resume forKey:@"loginChoice"];
    [prefs setBool:(selection & CalendarContent)!=0 forKey:@"leafShown"];
    if (!saved) self.status.stringValue=@"开机自动打开的设置没能保存。请从「应用程序」打开万年历，再试一次。";
}
- (void)stop:(id)sender {
    self.running=NO; self.runningSelection=0; self.lastDay=nil; self.unconfirmedLockDay=nil;
    [self.midnightTimer invalidate]; self.midnightTimer=nil;
    [self hideLeaf];
    NSUserDefaults *prefs=NSUserDefaults.standardUserDefaults;
    [prefs setInteger:0 forKey:@"selection"];
    [prefs setBool:NO forKey:@"leafShown"];
    [prefs setBool:NO forKey:@"resumeDaily"];
    [prefs setBool:NO forKey:@"loginChoice"];
    for (NSButton *choice in self.choices) choice.state=NSControlStateValueOff;
    self.loginChoice.state=NSControlStateValueOff;
    SetDailyLogin(NO);
    [self preview:nil];
    self.status.stringValue=[self restore] ? @"已停止使用。" : @"有静态桌面未能还原，请检查原图和显示器后重试。";
}
- (BOOL)lockMatchesDay:(NSString *)day managedOnly:(BOOL)managedOnly {
    NSArray<NSScreen *> *screens=NSScreen.screens;
    if (!screens.count) return NO;
    for (NSScreen *screen in screens) {
        NSURL *actual=[NSWorkspace.sharedWorkspace desktopImageURLForScreen:screen];
        if (managedOnly && !IsOurFrame(actual)) continue;
        NSURL *expected=LockFrameURL(day,LockFrameSize(screen));
        if (![actual.URLByResolvingSymlinksInPath.path isEqual:expected.URLByResolvingSymlinksInPath.path]) return NO;
    }
    return YES;
}
- (void)recordSubmissionForDay:(NSString *)day {
    [NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(verifyLock:) object:nil];
    if ((self.runningSelection & LockContent) && ![self lockMatchesDay:day managedOnly:NO]) {
        self.unconfirmedLockDay=day;
        self.lastDay=nil;
        self.status.stringValue=[NSString stringWithFormat:@"正在等待系统更新 %@ 的锁屏。",day];
        [self performSelector:@selector(verifyLock:) withObject:nil afterDelay:1.5 inModes:@[NSRunLoopCommonModes]];
        return;
    }
    self.unconfirmedLockDay=nil;
    self.lastDay=day;
    self.status.stringValue=[NSString stringWithFormat:@"已按 %@ 更新。",day];
}
- (void)verifyLock:(id)sender {
    NSString *day=self.unconfirmedLockDay;
    if (self.running && [day isEqual:TodayKey()] && [self lockMatchesDay:day managedOnly:NO]) {
        self.unconfirmedLockDay=nil; self.lastDay=day;
        self.status.stringValue=[NSString stringWithFormat:@"已按 %@ 更新。",day];
    }
}
- (void)scheduleMidnight {
    [self.midnightTimer invalidate]; self.midnightTimer=nil;
    if (!self.running) return;
    NSCalendar *calendar=[[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
    calendar.timeZone=NSTimeZone.localTimeZone;
    NSDate *start=nil; NSTimeInterval length=0;
    if (![calendar rangeOfUnit:NSCalendarUnitDay startDate:&start interval:&length forDate:NSDate.date]) return;
    self.midnightTimer=[[NSTimer alloc] initWithFireDate:[start dateByAddingTimeInterval:length] interval:0
        target:self selector:@selector(clockChanged:) userInfo:nil repeats:NO];
    [NSRunLoop.mainRunLoop addTimer:self.midnightTimer forMode:NSRunLoopCommonModes];
}
- (void)clockChanged:(id)sender {
    if (!NSThread.isMainThread) { dispatch_async(dispatch_get_main_queue(), ^{ [self clockChanged:nil]; }); return; }
    [self scheduleMidnight];
    [self refresh:nil];
}
- (void)refresh:(id)sender {
    if (!NSThread.isMainThread) { dispatch_async(dispatch_get_main_queue(), ^{ [self refresh:nil]; }); return; }
    NSString *day=TodayKey();
    if (![self.previewDay isEqual:day]) [self preview:nil];
    if (!self.running || self.uninstalling) return;
    if (!IsEditionDay(day)) {
        if (self.layers.count || self.originals.count) [self restore];
        [self hideLeaf]; self.lastDay=nil; self.unconfirmedLockDay=nil; return;
    }
    if (!NSScreen.screens.count) return;
    if ([self.unconfirmedLockDay isEqual:day]) [self verifyLock:nil];
    if (!self.hasScreenRefresh && [self.lastDay isEqual:day] &&
        (!(self.runningSelection & LockContent) || [self lockMatchesDay:day managedOnly:YES])) return;
    self.hasScreenRefresh=NO;
    NSString *error=[self applySelection:self.runningSelection day:day];
    if (error) { self.hasScreenRefresh=YES; self.status.stringValue=error; }
    else [self recordSubmissionForDay:day];
}
- (void)screenChanged:(NSNotification *)note {
    if (!NSThread.isMainThread) { dispatch_async(dispatch_get_main_queue(), ^{ [self screenChanged:note]; }); return; }
    if (self.uninstalling) return;
    if ([note.name isEqual:NSApplicationDidChangeScreenParametersNotification] ||
        [note.name isEqual:NSWorkspaceDidWakeNotification]) [(LeafView *)self.leafPanel.contentView cancelDrag];
    [self preview:nil];
    if (!self.running) { if (self.originals.count) [self restore]; return; }
    if (!(self.runningSelection & LockContent) && self.originals.count) [self restoreConnected];
    self.hasScreenRefresh = YES;
    if (![note.name isEqual:NSApplicationDidChangeScreenParametersNotification]) {
        [self scheduleMidnight];
        [self refresh:nil];
    }
    [NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(refresh:) object:nil];
    [self performSelector:@selector(refresh:) withObject:nil afterDelay:.8 inModes:@[NSRunLoopCommonModes]];
}
- (void)lockStateChanged:(NSNotification *)note {
    if (!NSThread.isMainThread) { dispatch_async(dispatch_get_main_queue(), ^{ [self lockStateChanged:note]; }); return; }
    if (self.runningSelection & LockContent) [self screenChanged:note];
}
- (void)windowDidChangeScreen:(NSNotification *)note {
    if (note.object==self.window && self.choices) [self preview:nil];
}
- (void)show:(id)sender {
    if (![self.previewDay isEqual:TodayKey()]) [self preview:nil];
    [NSApp activateIgnoringOtherApps:YES]; [self.window makeKeyAndOrderFront:nil];
}
- (BOOL)applicationShouldHandleReopen:(NSApplication *)sender hasVisibleWindows:(BOOL)flag { [self show:nil]; return NO; }
- (void)applicationWillTerminate:(NSNotification *)note { if (self.originals.count) [self restore]; }
- (void)uninstall:(id)sender {
    if (self.uninstalling) return;
    NSBundle *bundle = NSBundle.mainBundle;
    NSURL *app = bundle.bundleURL;
    NSNumber *readOnly = nil;
    if (![app.pathExtension.lowercaseString isEqual:@"app"] ||
        ![app getResourceValue:&readOnly forKey:NSURLVolumeIsReadOnlyKey error:nil] || readOnly.boolValue) {
        self.status.stringValue = @"当前副本位于只读位置。从安装映像打开时，可退出并推出映像。要卸载已安装的副本，请从「应用程序」中打开。";
        return;
    }
    NSAlert *confirm = [NSAlert new];
    confirm.messageText = [NSString stringWithFormat:@"卸载%@？",self.window.title];
    confirm.informativeText = @"将停止自动换图，尝试还原已保存的壁纸，并把这个应用移到废纸篓。";
    [confirm addButtonWithTitle:@"取消"];
    [confirm addButtonWithTitle:@"卸载"];
    if ([confirm runModal] != NSAlertSecondButtonReturn) return;
    self.uninstalling = YES;
    self.running = NO; self.runningSelection=0; self.unconfirmedLockDay=nil;
    [self.midnightTimer invalidate]; self.midnightTimer=nil;
    [NSUserDefaults.standardUserDefaults setInteger:0 forKey:@"selection"];
    [self hideLeaf]; [NSUserDefaults.standardUserDefaults setBool:NO forKey:@"leafShown"];
    [NSUserDefaults.standardUserDefaults setBool:NO forKey:@"resumeDaily"];
    SetDailyLogin(NO);
    self.lastDay = nil;
    BOOL restored = [self restore];
    void (^finish)(BOOL, NSError *) = ^(BOOL moved, NSError *error) {
        if (!moved) {
            self.uninstalling = NO;
            self.status.stringValue = [NSString stringWithFormat:@"换图已停止。应用仍在原处。%@",
                                       error.localizedDescription ?: @"请检查安装位置的权限。"];
            return;
        }
        BOOL clean = NO;
        if (restored) {
            clean = ClearSampleFrames();
            [NSUserDefaults.standardUserDefaults removePersistentDomainForName:bundle.bundleIdentifier];
            [NSUserDefaults.standardUserDefaults synchronize];
        }
        if (!clean) {
            NSAlert *note = [NSAlert new];
            note.messageText = @"应用已移到废纸篓";
            note.informativeText = restored ? @"部分缓存无法移除。" : @"还有屏幕未能还原，已保留原图记录和缓存。需要继续还原时，可重新安装。";
            [note runModal];
        }
        [NSApp terminate:nil];
    };
    NSError *error = nil;
    if ([NSFileManager.defaultManager trashItemAtURL:app resultingItemURL:NULL error:&error]) { finish(YES,nil); return; }
    if ([error.domain isEqual:NSCocoaErrorDomain] && error.code == NSFileWriteNoPermissionError) {
        [NSWorkspace.sharedWorkspace recycleURLs:@[app] completionHandler:^(NSDictionary<NSURL *,NSURL *> *locations, NSError *recycleError) {
            dispatch_async(dispatch_get_main_queue(), ^{ finish(locations[app] != nil,recycleError); });
        }];
    } else { finish(NO,error); }
}
- (NSTextField *)label:(NSString *)value bold:(BOOL)bold {
    NSTextField *l = [NSTextField labelWithString:value];
    l.font = bold ? [NSFont systemFontOfSize:23 weight:NSFontWeightSemibold] : [NSFont systemFontOfSize:12];
    return l;
}
- (void)buildWindow {
    self.window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,462,358) styleMask:
        NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable backing:NSBackingStoreBuffered defer:NO];
    self.window.releasedWhenClosed = NO; self.window.title = [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleDisplayName"]; self.window.delegate = self;
    [self.window center];
    NSView *root = [[SettingsBackground alloc] initWithFrame:NSMakeRect(0,0,462,358)];
    self.window.contentView = root;
    NSStackView *stack = [NSStackView new]; stack.orientation = NSUserInterfaceLayoutOrientationVertical;
    stack.alignment = NSLayoutAttributeLeading; stack.spacing = 12; stack.translatesAutoresizingMaskIntoConstraints = NO;
    [root addSubview:stack];
    [NSLayoutConstraint activateConstraints:@[[stack.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:22],
        [stack.trailingAnchor constraintEqualToAnchor:root.trailingAnchor constant:-22],
        [stack.topAnchor constraintEqualToAnchor:root.topAnchor constant:18]]];
    [stack addArrangedSubview:[self label:@"壁纸与桌面万年历" bold:YES]];
    NSMutableArray *views=[NSMutableArray array];
    NSStackView *pair = [NSStackView new]; pair.spacing = 12; pair.distribution = NSStackViewDistributionFillEqually;
    for (NSString *caption in @[@"桌面 · 薄荷便笺", @"锁屏 · 每日轮换", @"独立万年历"]) {
        NSImageView *image = [NSImageView new]; image.imageScaling = NSImageScaleProportionallyUpOrDown;
        image.accessibilityLabel = caption; [views addObject:image];
        [image setContentCompressionResistancePriority:1 forOrientation:NSLayoutConstraintOrientationHorizontal];
        [image setContentHuggingPriority:1 forOrientation:NSLayoutConstraintOrientationHorizontal];
        NSTextField *label=[self label:caption bold:NO];
        NSStackView *item = [NSStackView stackViewWithViews:@[image,label]];
        item.orientation = NSUserInterfaceLayoutOrientationVertical; item.spacing = 4;
        [pair addArrangedSubview:item]; [image.heightAnchor constraintEqualToConstant:110].active=YES;
        [image.widthAnchor constraintEqualToAnchor:item.widthAnchor].active=YES;
    }
    self.previews = views; [stack addArrangedSubview:pair];
    [pair.widthAnchor constraintEqualToAnchor:stack.widthAnchor].active=YES;
    [pair.widthAnchor constraintEqualToConstant:418].active=YES;
    NSUserDefaults *prefs=NSUserDefaults.standardUserDefaults;
    NSNumber *saved=[prefs objectForKey:@"selection"];
    NSNumber *legacy=[prefs objectForKey:@"mode"];
    int selection=NormalizeDisplaySelection(saved ? saved.longLongValue : (legacy ? SelectionFromLegacyMode(legacy.intValue) : 0));
    NSStackView *row=[NSStackView stackViewWithViews:@[[self label:@"显示内容" bold:NO]]];
    row.spacing=14;
    NSMutableArray *choices=[NSMutableArray array];
    for (NSString *name in @[@"桌面",@"锁屏",@"独立万年历"]) {
        NSButton *choice=[NSButton checkboxWithTitle:name target:self action:@selector(preview:)];
        choice.tag=1<<choices.count;
        choice.state=(selection & choice.tag) ? NSControlStateValueOn : NSControlStateValueOff;
        [choices addObject:choice]; [row addArrangedSubview:choice];
    }
    self.choices=choices;
    [stack addArrangedSubview:row];
    self.loginChoice=[NSButton checkboxWithTitle:@"开机后自动打开万年历" target:nil action:NULL];
    self.loginChoice.state=[NSUserDefaults.standardUserDefaults boolForKey:@"loginChoice"]?NSControlStateValueOn:NSControlStateValueOff;
    [stack addArrangedSubview:self.loginChoice];
    self.status = [NSTextField wrappingLabelWithString:@" "]; self.status.font=[NSFont systemFontOfSize:12];
    self.status.textColor=NSColor.secondaryLabelColor; self.status.maximumNumberOfLines=3;
    [stack addArrangedSubview:self.status]; [self.status.widthAnchor constraintEqualToAnchor:stack.widthAnchor].active=YES;
    [self.status.heightAnchor constraintEqualToConstant:46].active=YES;
    NSButton *apply=[NSButton buttonWithTitle:@"应用选择" target:self action:@selector(apply:)]; apply.keyEquivalent=@"\r"; self.applyButton=apply;
    NSButton *uninstall = [NSButton buttonWithTitle:@"一键卸载" target:self action:@selector(uninstall:)];
    NSStackView *buttons=[NSStackView stackViewWithViews:@[apply,[NSButton buttonWithTitle:@"停止使用" target:self action:@selector(stop:)],
                                                           [NSView new],uninstall]];
    [stack addArrangedSubview:buttons];
    [buttons.widthAnchor constraintEqualToAnchor:stack.widthAnchor].active=YES;
    [self preview:nil];
}
- (void)applicationDidFinishLaunching:(NSNotification *)n {
    NSArray *args=NSProcessInfo.processInfo.arguments;
    BOOL dailyLogin = [args containsObject:@"--daily-login"];
    if (dailyLogin) {
        NSUserDefaults *prefs = NSUserDefaults.standardUserDefaults;
        if (![prefs boolForKey:@"resumeDaily"] ||
            (!IsEditionDay(TodayKey()) && ![prefs dictionaryForKey:SnapshotKey].count)) {
            [NSApp terminate:nil]; return;
        }
        for (NSRunningApplication *copy in [NSRunningApplication runningApplicationsWithBundleIdentifier:NSBundle.mainBundle.bundleIdentifier]) {
            if (copy.processIdentifier != NSProcessInfo.processInfo.processIdentifier && !copy.terminated) {
                [NSApp terminate:nil]; return;
            }
        }
    }
    [self buildWindow];
    NSUInteger shot=[args indexOfObject:@"--snapshot"];
    if (shot!=NSNotFound && shot+1<args.count) {
        [self.window.contentView layoutSubtreeIfNeeded]; NSView *v=self.window.contentView;
        NSBitmapImageRep *rep=[v bitmapImageRepForCachingDisplayInRect:v.bounds];
        [v cacheDisplayInRect:v.bounds toBitmapImageRep:rep];
        [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:args[shot+1] atomically:YES];
        [NSApp terminate:nil]; return;
    }
    NSUserDefaults *prefs=NSUserDefaults.standardUserDefaults;
    [prefs setInteger:self.selection forKey:@"selection"];
    [prefs removeObjectForKey:@"desktopCalendarDefaultSet"];
    [prefs removeObjectForKey:@"mode"];
    [prefs removeObjectForKey:@"calendarDate"];
    // Refresh an existing opt-in after the application bundle has been renamed.
    if (!dailyLogin && [NSUserDefaults.standardUserDefaults boolForKey:@"resumeDaily"]) SetDailyLogin(YES);
    self.originals=[[NSUserDefaults.standardUserDefaults dictionaryForKey:SnapshotKey] mutableCopy] ?: [NSMutableDictionary dictionary];
    NSInteger selection=self.selection;
    if (self.originals.count && !(selection & LockContent)) [self restore];
    self.item=[NSStatusBar.systemStatusBar statusItemWithLength:NSVariableStatusItemLength];
    self.item.button.title=@"万年历"; self.item.button.toolTip=self.window.title; NSMenu *menu=[NSMenu new];
    [menu addItemWithTitle:@"壁纸设置…" action:@selector(show:) keyEquivalent:@""].target=self;
    [menu addItemWithTitle:@"停止使用并还原" action:@selector(stop:) keyEquivalent:@""].target=self;
    [menu addItem:NSMenuItem.separatorItem];
    [menu addItemWithTitle:@"退出卜卜万年历" action:@selector(terminate:) keyEquivalent:@"q"];
    self.item.menu=menu;
    NSTimer *check=[NSTimer timerWithTimeInterval:15 target:self selector:@selector(refresh:) userInfo:nil repeats:YES];
    [NSRunLoop.mainRunLoop addTimer:check forMode:NSRunLoopCommonModes];
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(screenChanged:) name:NSApplicationDidChangeScreenParametersNotification object:nil];
    NSNotificationCenter *workspace=NSWorkspace.sharedWorkspace.notificationCenter;
    for (NSNotificationName name in @[NSWorkspaceDidWakeNotification, NSWorkspaceScreensDidWakeNotification,
                                      NSWorkspaceSessionDidBecomeActiveNotification])
        [workspace addObserver:self selector:@selector(screenChanged:) name:name object:nil];
    [workspace addObserver:self selector:@selector(refresh:) name:NSWorkspaceActiveSpaceDidChangeNotification object:nil];
    // Lock/unlock broadcasts are additional hints; midnight, wake and verification work independently.
    for (NSString *name in @[@"com.apple.screenIsLocked",@"com.apple.screenIsUnlocked"])
        [NSDistributedNotificationCenter.defaultCenter addObserver:self selector:@selector(lockStateChanged:) name:name
            object:nil suspensionBehavior:NSNotificationSuspensionBehaviorDeliverImmediately];
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(screenChanged:) name:NSSystemTimeZoneDidChangeNotification object:nil];
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(clockChanged:) name:NSCalendarDayChangedNotification object:nil];
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(clockChanged:) name:NSSystemClockDidChangeNotification object:nil];
    if (selection) {
        // Selection is saved by Apply and cleared by Stop. Resume it on manual launch as well as at login.
        self.running=YES; self.runningSelection=selection;
        [self scheduleMidnight]; [self refresh:nil];
        [prefs setBool:(selection & CalendarContent)!=0 forKey:@"leafShown"];
        if (dailyLogin) return;
    }
    [self show:nil];
}
@end

int main(void) { @autoreleasepool {
    NSApplication *app=NSApplication.sharedApplication; [app setActivationPolicy:NSApplicationActivationPolicyRegular];
    App *delegate=[App new]; app.delegate=delegate; [app run]; (void)delegate;
} return 0; }
