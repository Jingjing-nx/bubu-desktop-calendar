#pragma once

// Both window systems pass screen-space rectangles with a downward y axis.
typedef struct { double x, y, w, h; } LeafBox;
typedef struct { double x, y, size; } LeafPlacement;
enum { LeafLeft=1, LeafRight=2, LeafTop=4, LeafBottom=8 };
static const LeafPlacement InitialLeafPlacement={.94,.88,.40};

static inline double LeafMin(double a,double b) { return a<b?a:b; }
static inline double LeafLimit(double v,double lo,double hi) { return !(v>=lo)?lo:(v>hi?hi:v); }
static inline double LeafCapacity(LeafBox area) { return LeafMin(area.w,area.h*.75); }
static inline double LeafWidth(double desired,double minimum,double maximum) {
    int units=(int)(maximum/3);
    if(units<1) return maximum;
    return 3*LeafLimit((int)(desired/3+.5),LeafMin((int)((minimum+2)/3),units),units);
}
static inline LeafBox LeafFit(LeafBox area,double x,double y,double width,double minimum) {
    double w=LeafWidth(width,minimum,LeafCapacity(area)),h=w*4/3;
    LeafBox box={LeafLimit(x,area.x,area.x+area.w-w),LeafLimit(y,area.y,area.y+area.h-h),w,h};
    return box;
}
static inline LeafBox LeafRestore(LeafBox area,LeafPlacement place,double minimum) {
    if(!(place.size>0 && place.size<=1)) place=InitialLeafPlacement;
    double w=LeafWidth(LeafCapacity(area)*place.size,minimum,LeafCapacity(area));
    return LeafFit(area,area.x+(area.w-w)*place.x,area.y+(area.h-w*4/3)*place.y,w,minimum);
}
static inline LeafPlacement LeafRemember(LeafBox box,LeafBox area) {
    if(!(LeafCapacity(area)>0)) return InitialLeafPlacement;
    LeafPlacement p={area.w>box.w?(box.x-area.x)/(area.w-box.w):.5,
                     area.h>box.h?(box.y-area.y)/(area.h-box.h):.5,
                     box.w/LeafCapacity(area)};
    p.x=LeafLimit(p.x,0,1); p.y=LeafLimit(p.y,0,1); p.size=LeafLimit(p.size,0,1);
    return p;
}
static inline int LeafCorner(double x,double y,double w,double h,double hit) {
    int horizontal=x<hit?LeafLeft:(x>w-hit?LeafRight:0);
    int vertical=y<hit?LeafTop:(y>h-hit?LeafBottom:0);
    return horizontal && vertical ? horizontal|vertical : 0;
}
static inline LeafBox LeafResize(LeafBox start,LeafBox area,int corner,double dx,double dy,double minimum) {
    int left=corner&LeafLeft,top=corner&LeafTop;
    double ax=left?start.x+start.w:start.x,ay=top?start.y+start.h:start.y;
    double roomX=left?ax-area.x:area.x+area.w-ax,roomY=top?ay-area.y:area.y+area.h-ay;
    // Project the pointer movement onto the 3:4 diagonal. The opposite corner stays put.
    double delta=(9*(left?-dx:dx)+12*(top?-dy:dy))/25;
    double w=LeafWidth(start.w+delta,minimum,LeafMin(roomX,roomY*.75));
    return LeafFit(area,left?ax-w:ax,top?ay-w*4/3:ay,w,minimum);
}
