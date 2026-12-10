#include "../shared/leaf_geometry.h"

static NSImage *LeafPicture(NSString *day) {
    static NSString *last; static NSImage *picture;
    if ([last isEqual:day]) return picture;
    CGImageRef sheet=ReadArt(ArtURL(@"desktop",day));
    if (!sheet) return nil;
    DesktopRegion r=DesktopRegions[DesktopLeafIndex];
    CGImageRef leaf=NULL;
    if (CGImageGetWidth(sheet)==SheetWidth && CGImageGetHeight(sheet)==SheetHeight)
        leaf=CGImageCreateWithImageInRect(sheet,CGRectMake(r.sx,r.sy,r.width,r.height));
    CGImageRelease(sheet);
    if (!leaf) return nil;
    picture=[[NSImage alloc] initWithCGImage:leaf size:NSMakeSize(r.width,r.height)];
    CGImageRelease(leaf);
    last=[day copy]; return picture;
}

static LeafBox LeafScreenBox(NSRect r) {
    return (LeafBox){NSMinX(r),-NSMaxY(r),NSWidth(r),NSHeight(r)};
}
static NSRect LeafNSRect(LeafBox r) { return NSMakeRect(r.x,-r.y-r.h,r.w,r.h); }

@interface LeafView : NSView
@property(strong) NSImage *leaf;
@property(copy) NSString *sourceDay;
@property(strong) NSImage *browsedLeaf;
@property(strong) NSTrackingArea *area;
@property(strong) NSScreen *dragScreen;
@property NSPoint startPointer;
@property LeafBox startBox;
@property LeafPlacement startPlace;
@property NSInteger corner;
@property BOOL dragging,hovered;
- (void)placeOnSavedScreen;
- (void)cancelDrag;
@end

@implementation LeafView
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }
- (BOOL)shouldDelayWindowOrderingForEvent:(NSEvent *)e { return YES; }
- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    if (self.area) [self removeTrackingArea:self.area];
    self.area=[[NSTrackingArea alloc] initWithRect:NSZeroRect options:NSTrackingInVisibleRect|NSTrackingActiveAlways|
        NSTrackingMouseEnteredAndExited|NSTrackingMouseMoved owner:self userInfo:nil];
    [self addTrackingArea:self.area];
}
- (void)drawRect:(NSRect)dirty {
    NSRect r=self.bounds;
    NSGraphicsContext.currentContext.imageInterpolation=NSImageInterpolationHigh;
    [(self.browsedLeaf ?: self.leaf) drawInRect:r fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1 respectFlipped:YES hints:nil];
    if (self.hovered || self.dragging) {
        for (NSInteger i=0; i<4; ++i) {
            CGFloat x=i&1?NSMaxX(r)-4:4, y=i&2?NSMaxY(r)-4:4;
            NSBezierPath *edge=[NSBezierPath bezierPath];
            [edge moveToPoint:NSMakePoint(x+(i&1?-10:10),y)]; [edge lineToPoint:NSMakePoint(x,y)];
            [edge lineToPoint:NSMakePoint(x,y+(i&2?-10:10))];
            edge.lineWidth=3; [NSColor.whiteColor setStroke]; [edge stroke];
            edge.lineWidth=1.5; [[NSColor colorWithSRGBRed:.12 green:.33 blue:.27 alpha:1] setStroke]; [edge stroke];
        }
    }
}
- (int)cornerAt:(NSEvent *)e {
    NSPoint p=[self convertPoint:e.locationInWindow fromView:nil];
    return LeafCorner(p.x,p.y,NSWidth(self.bounds),NSHeight(self.bounds),17);
}
- (void)mouseEntered:(NSEvent *)e { self.hovered=YES; self.needsDisplay=YES; [self mouseMoved:e]; }
- (void)mouseExited:(NSEvent *)e { self.hovered=NO; self.needsDisplay=YES; if(!self.dragging) [NSCursor.arrowCursor set]; }
- (void)mouseMoved:(NSEvent *)e {
    if (!self.dragging) [([self cornerAt:e]?NSCursor.crosshairCursor:NSCursor.openHandCursor) set];
}
- (void)cancelDrag {
    if (!self.dragging) return;
    self.dragging=NO;self.dragScreen=nil;self.needsDisplay=YES;
    [NSCursor.arrowCursor set];[self placeOnSavedScreen];
}
- (void)placeOnSavedScreen {
    if (self.dragging) return;
    NSDictionary *saved=[NSUserDefaults.standardUserDefaults dictionaryForKey:@"leafPlacement"];
    NSScreen *screen=NSScreen.screens.firstObject;
    for (NSScreen *candidate in NSScreen.screens)
        if ([DisplayKey(candidate) isEqual:saved[@"screen"]]) { screen=candidate; break; }
    if (!screen || NSIsEmptyRect(screen.visibleFrame)) return;
    LeafPlacement place=InitialLeafPlacement;
    if ([saved[@"size"] doubleValue]>0) {
        place=(LeafPlacement){[saved[@"x"] doubleValue],[saved[@"y"] doubleValue],[saved[@"size"] doubleValue]};
    }
    [self.window setFrame:LeafNSRect(LeafRestore(LeafScreenBox(screen.visibleFrame),place,84)) display:YES];
}
- (void)mouseDown:(NSEvent *)e {
    [NSApp preventWindowOrdering];
    self.dragScreen=self.window.screen ?: NSScreen.screens.firstObject;
    if (!self.dragScreen || NSIsEmptyRect(self.dragScreen.visibleFrame)) return;
    self.startPointer=[self.window convertPointToScreen:e.locationInWindow];
    self.startBox=LeafScreenBox(self.window.frame);
    self.startPlace=LeafRemember(self.startBox,LeafScreenBox(self.dragScreen.visibleFrame));
    self.corner=[self cornerAt:e]; self.dragging=YES;
    [(self.corner?NSCursor.crosshairCursor:NSCursor.closedHandCursor) set]; self.needsDisplay=YES;
}
- (void)mouseDragged:(NSEvent *)e {
    if (!self.dragging) return;
    NSPoint p=[self.window convertPointToScreen:e.locationInWindow];
    NSScreen *screen=self.dragScreen;
    if (!self.corner) {
        for (NSScreen *candidate in NSScreen.screens)
            if (NSPointInRect(p,candidate.frame)) { screen=candidate; break; }
    }
    LeafBox work=LeafScreenBox(screen.visibleFrame), start=self.startBox, box;
    if (self.corner) box=LeafResize(start,work,(int)self.corner,p.x-self.startPointer.x,self.startPointer.y-p.y,84);
    else {
        double width=LeafRestore(work,self.startPlace,84).w;
        box=LeafFit(work,p.x-(self.startPointer.x-start.x)*width/start.w,
                    -p.y-(-self.startPointer.y-start.y)*width/start.w,width,84);
    }
    [self.window setFrame:LeafNSRect(box) display:YES];
}
- (void)mouseUp:(NSEvent *)e {
    if (!self.dragging) return;
    [self mouseDragged:e];
    self.dragging=NO;
    NSScreen *screen=self.window.screen ?: self.dragScreen;
    if (!screen || NSIsEmptyRect(screen.visibleFrame)) { self.dragScreen=nil;[self placeOnSavedScreen];return; }
    LeafPlacement place=LeafRemember(LeafScreenBox(self.window.frame),LeafScreenBox(screen.visibleFrame));
    [NSUserDefaults.standardUserDefaults setObject:@{@"screen":DisplayKey(screen),@"x":@(place.x),
        @"y":@(place.y),@"size":@(place.size)} forKey:@"leafPlacement"];
    self.dragScreen=nil; self.needsDisplay=YES; [self mouseMoved:e];
}
@end

@interface LeafPanel : NSPanel @end
@implementation LeafPanel
- (BOOL)canBecomeKeyWindow { return NO; }
- (BOOL)canBecomeMainWindow { return NO; }
@end

static LeafPanel *NewLeafPanel(void) {
    LeafPanel *w=[[LeafPanel alloc] initWithContentRect:NSMakeRect(0,0,240,320)
        styleMask:NSWindowStyleMaskBorderless|NSWindowStyleMaskNonactivatingPanel backing:NSBackingStoreBuffered defer:NO];
    w.releasedWhenClosed=NO; w.hidesOnDeactivate=NO; w.canHide=NO; w.floatingPanel=NO;
    w.level=CGWindowLevelForKey(kCGDesktopIconWindowLevelKey)+1;
    w.collectionBehavior=NSWindowCollectionBehaviorCanJoinAllSpaces|NSWindowCollectionBehaviorStationary|NSWindowCollectionBehaviorIgnoresCycle;
    w.excludedFromWindowsMenu=YES; w.acceptsMouseMovedEvents=YES; w.hasShadow=YES; w.title=@"卜卜桌面万年历";
    LeafView *view=[[LeafView alloc] initWithFrame:NSMakeRect(0,0,240,320)];
    view.accessibilityLabel=@"卜卜万年历，拖动历页移动，拖动四角等比缩放";
    w.contentView=view; return w;
}
