#pragma once
#include "desktop_paper.h"
#include "leaf_geometry.h"

enum { NavPrevious=-1, NavNext=-2, NavToday=-3, NavPicker=-4, NavMonth=-5 };
typedef struct { int today, selected; } CalendarBrowse;

static inline void CalendarSetToday(CalendarBrowse *state,int day) {
    if(day<1 || day>31) day=0;
    if(state->today!=day) state->selected=state->today=day;
}
static inline int CalendarTarget(CalendarBrowse state,int action) {
    if(!state.today) return 0;
    int day=action;
    if(action==NavPrevious) day=state.selected-1;
    if(action==NavNext) day=state.selected+1;
    if(action==NavToday) day=state.today;
    return day>=1 && day<=31 ? day : 0;
}
static inline int CalendarContains(LeafBox box,double x,double y) {
    return x>=box.x && x<box.x+box.w && y>=box.y && y<box.y+box.h;
}
// Map an intact dated tile through the same paper slices used to draw this monitor.
static inline LeafBox CalendarTile(const PaperLayout *layout,int index) {
    DesktopRegion tile=DesktopRegions[index];
    for(int i=0;i<layout->count;++i) {
        PaperSlice s=layout->slices[i];
        if(tile.x<s.sx || tile.y<s.sy || tile.x+tile.width>s.sx+s.sw || tile.y+tile.height>s.sy+s.sh) continue;
        double sx=(double)s.w/s.sw,sy=(double)s.h/s.sh;
        LeafBox box={s.x+(tile.x-s.sx)*sx,s.y+(tile.y-s.sy)*sy,tile.width*sx,tile.height*sy};
        return box;
    }
    LeafBox empty={0,0,0,0};return empty;
}
// The printed December 2026 calendar starts on Tuesday. Weekend numbers leave space for the 休 mark.
static inline LeafBox CalendarCell(LeafBox month,int day) {
    int col=day%7,row=day/7;
    double x=60+125.2*col-(col>=5?12:0),y=188+62*row;
    LeafBox r={month.x+(x-54)*month.w/888,month.y+(y-30)*month.h/480,108*month.w/888,60*month.h/480};
    return r;
}
static inline int CalendarHit(LeafBox month,double x,double y) {
    for(int i=1;i<=31;++i) if(CalendarContains(CalendarCell(month,i),x,y)) return i;
    return 0;
}
static inline LeafBox CalendarInside(LeafBox box,LeafBox safe) {
    box.w=LeafMin(box.w,safe.w);box.h=LeafMin(box.h,safe.h);
    box.x=LeafLimit(box.x,safe.x,safe.x+safe.w-box.w);box.y=LeafLimit(box.y,safe.y,safe.y+safe.h-box.h);
    return box;
}
static inline LeafBox CalendarButton(LeafBox paper,LeafBox safe,double unit,int action,int widget,int manual) {
    double size=LeafLimit(paper.w*.115,24*unit,34*unit),gap=4*unit;
    LeafBox box={0,paper.y+(paper.h-size)/2,size,size};
    if(action==NavPrevious || action==NavNext) {
        box.x=action==NavPrevious?paper.x-size-gap:paper.x+paper.w+gap;
    } else {
        box.w=(action==NavPicker?64:76)*unit;box.h=25*unit;
        box.x=paper.x+(paper.w-box.w)/2;
        if(widget && manual) {
            double pair=146*unit;
            double start=LeafLimit(paper.x+(paper.w-pair)/2,safe.x,safe.x+safe.w-pair);
            box.x=start+(action==NavPicker?0:70*unit);
        }
        box.y=paper.y-gap-box.h;
        if(box.y<safe.y) box.y=paper.y+paper.h+gap;
    }
    return CalendarInside(box,safe);
}
static inline LeafBox CalendarPopup(LeafBox paper,LeafBox safe,double unit) {
    double width=LeafMin(296*unit,safe.w),height=width*480/888;
    if(height>safe.h) {height=safe.h;width=height*888/480;}
    double top=paper.y-34*unit-height;
    if(top<safe.y) top=paper.y+34*unit;
    LeafBox box={paper.x+(paper.w-width)/2,top,width,height};
    return CalendarInside(box,safe);
}
