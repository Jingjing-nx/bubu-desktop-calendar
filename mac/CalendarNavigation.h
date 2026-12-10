// Small, nonactivating panels keep the paper itself and the rest of the desktop available to Finder.
@interface AlmanacButton : NSButton
@property NSInteger today,selected;
@end
@implementation AlmanacButton
- (BOOL)acceptsFirstMouse:(NSEvent *)event { return YES; }
- (BOOL)shouldDelayWindowOrderingForEvent:(NSEvent *)event { return YES; }
- (void)drawRect:(NSRect)dirty {
    NSRect r=self.bounds;
    NSColor *green=[NSColor colorWithSRGBRed:.08 green:.32 blue:.22 alpha:1];
    if(self.tag>0) {
        [[NSColor colorWithWhite:1 alpha:.012] setFill];NSRectFill(r);
        if(self.tag==self.selected && self.tag!=self.today) {
            NSRect ring=NSInsetRect(r,r.size.width*.15,MAX(1,r.size.height*.04));
            NSBezierPath *p=[NSBezierPath bezierPathWithRoundedRect:ring xRadius:ring.size.height/2 yRadius:ring.size.height/2];
            [green setStroke];p.lineWidth=1.5;[p stroke];
        }
        return;
    }
    BOOL arrow=self.tag==NavPrevious || self.tag==NavNext;
    NSRect inner=NSInsetRect(r,1.2,1.2);
    NSBezierPath *pill=[NSBezierPath bezierPathWithRoundedRect:inner xRadius:NSHeight(inner)/2 yRadius:NSHeight(inner)/2];
    [(self.highlighted?[NSColor colorWithSRGBRed:.85 green:.94 blue:.86 alpha:1]:[NSColor colorWithSRGBRed:1 green:.99 blue:.95 alpha:1]) setFill];[pill fill];
    [[NSColor colorWithSRGBRed:.44 green:.60 blue:.49 alpha:1] setStroke];pill.lineWidth=1;[pill stroke];
    if(!self.enabled) green=NSColor.grayColor;
    if(arrow) {
        CGFloat direction=self.tag==NavPrevious?-1:1, x=NSMidX(r),y=NSMidY(r),n=NSHeight(r)*.145;
        NSBezierPath *path=[NSBezierPath bezierPath];
        [path moveToPoint:NSMakePoint(x-direction*n*.5,y-n)];[path lineToPoint:NSMakePoint(x+direction*n*.5,y)];
        [path lineToPoint:NSMakePoint(x-direction*n*.5,y+n)];path.lineJoinStyle=NSRoundLineJoinStyle;path.lineWidth=2;[green setStroke];[path stroke];
    } else {
        NSDictionary *style=@{NSFontAttributeName:[NSFont systemFontOfSize:12 weight:NSFontWeightSemibold],NSForegroundColorAttributeName:green};
        NSSize size=[self.title sizeWithAttributes:style];
        [self.title drawAtPoint:NSMakePoint(NSMidX(r)-size.width/2,NSMidY(r)-size.height/2) withAttributes:style];
    }
}
@end

static AlmanacButton *DateButton(NSInteger action,id target,SEL handler) {
    AlmanacButton *b=[AlmanacButton new];b.bordered=NO;b.tag=action;b.target=target;b.action=handler;
    b.title=action>0?[NSString stringWithFormat:@"12月%ld日",(long)action]:
        action==NavPrevious?@"上一天":action==NavNext?@"下一天":action==NavToday?@"回到今天":@"选日期";
    b.toolTip=b.title;b.accessibilityLabel=b.title;
    return b;
}
@interface AlmanacPanel : LeafPanel
@property NSInteger role;
@property BOOL popup;
@property (strong) NSImageView *monthImage;
@end
@implementation AlmanacPanel @end

static NSImage *NavigationMonth(NSString *day) {
    static NSString *cached; static NSImage *image;
    if([day isEqual:cached]) return image;
    CGImageRef sheet=ReadArt(ArtURL(@"desktop",day));if(!sheet)return nil;
    DesktopRegion r=DesktopRegions[1];
    CGImageRef tile=CGImageCreateWithImageInRect(sheet,CGRectMake(r.sx,r.sy,r.width,r.height));CGImageRelease(sheet);
    if(!tile)return nil;
    image=[[NSImage alloc] initWithCGImage:tile size:NSMakeSize(r.width,r.height)];CGImageRelease(tile);cached=[day copy];return image;
}
static void PlaceDatePanel(NSMutableDictionary *panels,NSMutableSet *used,NSString *key,NSInteger role,LeafBox box,
                           CalendarBrowse browse,BOOL popup,NSImage *month,id target,SEL handler) {
    if(box.w<=0||box.h<=0) return;
    [used addObject:key];AlmanacPanel *p=panels[key];
    if(!p) {
        p=[[AlmanacPanel alloc] initWithContentRect:LeafNSRect(box) styleMask:NSWindowStyleMaskBorderless|NSWindowStyleMaskNonactivatingPanel backing:NSBackingStoreBuffered defer:NO];
        p.role=role;p.releasedWhenClosed=NO;p.opaque=NO;p.backgroundColor=NSColor.clearColor;p.hidesOnDeactivate=NO;
        p.excludedFromWindowsMenu=YES;p.collectionBehavior=NSWindowCollectionBehaviorCanJoinAllSpaces|NSWindowCollectionBehaviorStationary|NSWindowCollectionBehaviorIgnoresCycle;
        p.level=CGWindowLevelForKey(kCGDesktopIconWindowLevelKey)+(popup?3:2);p.hasShadow=popup;
        if(role==NavMonth) {
            p.monthImage=[[NSImageView alloc] initWithFrame:NSZeroRect];p.monthImage.imageScaling=NSImageScaleAxesIndependently;
            [p.contentView addSubview:p.monthImage];
            for(int i=1;i<=31;++i)[p.contentView addSubview:DateButton(i,target,handler)];
        } else [p.contentView addSubview:DateButton(role,target,handler)];
        panels[key]=p;
    }
    NSRect frame=LeafNSRect(box);if(!NSEqualRects(p.frame,frame))[p setFrame:frame display:NO];
    p.popup=popup;
    if(role==NavMonth){p.monthImage.frame=p.contentView.bounds;p.monthImage.image=popup?month:nil;p.monthImage.hidden=!popup;}
    for(NSView *child in p.contentView.subviews) {
        if(![child isKindOfClass:AlmanacButton.class])continue;
        AlmanacButton *btn=(AlmanacButton *)child;
        if(role==NavMonth) {
            LeafBox r=CalendarCell((LeafBox){0,0,box.w,box.h},(int)btn.tag);
            btn.frame=NSMakeRect(r.x,box.h-r.y-r.h,r.w,r.h);
        } else btn.frame=p.contentView.bounds;
        btn.today=browse.today;btn.selected=browse.selected;
        btn.enabled=btn.tag==NavPicker || CalendarTarget(browse,(int)btn.tag)>0;btn.needsDisplay=YES;
    }
    if(!p.visible)[p orderFrontRegardless];
}
