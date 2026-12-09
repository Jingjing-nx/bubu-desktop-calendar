#pragma once
#include "lock_layout.h"

static inline int SceneForDate(int year, int month, int day) {
    static const int starts[]={0,31,59,90,120,151,181,212,243,273,304,334,365};
    if(month<1 || month>12 || day<1 || day>starts[month]-starts[month-1]) return -1;
    int index;
    if(year==2026 && month==12) index=day-1;
    else if(year==2027) index=31+starts[month-1]+day-1;
    else return -1;
    return (unsigned)index < sizeof LockRotation / sizeof LockRotation[0] ? LockRotation[index] : -1;
}

// Pick the supplied layout with the largest uncropped area on this screen.
static inline int LockAspect(double width, double height) {
    return width*width*45 >= height*height*128 ? 0 : 1;
}

enum { LockLeft, LockRight, LockTop, LockBottom };
typedef struct { int x,y,w,h; } LockRect;
typedef struct { LockRect scene,edge[4]; } LockFrameLayout;

// The samples describe the colour at the centre of each of 16 equal bands.
// Interpolate in sRGB before drawing so AppKit and GDI+ use the same colours.
static inline void LockBandColor(const unsigned char samples[16][3],int at,int length,unsigned char rgb[3]) {
    int den=2*length,n=(2*at+1)*16-length;
    if(n<0) n=0;
    if(n>15*den) n=15*den;
    int i=n/den,j=i<15?i+1:i,frac=n%den;
    for(int c=0;c<3;c++) rgb[c]=(unsigned char)(((den-frac)*samples[i][c]+frac*samples[j][c]+den/2)/den);
}

// The complete poster stays centred. Extend only the colours along its outer edge.
static inline LockFrameLayout LockLayout(int width,int height,int aspect) {
    LockFrameLayout frame={{0,0,0,0},{{0,0,0,0}}};
    if(width<1 || height<1) return frame;
    int sourceHeight=aspect?2000:1800;
    int w=width,h=height;
    if((long long)width*sourceHeight>(long long)height*3200)
        w=(int)(((long long)height*3200+sourceHeight/2)/sourceHeight);
    else h=(int)(((long long)width*sourceHeight+1600)/3200);
    if(w<1) w=1;
    if(h<1) h=1;
    int x=(width-w)/2,y=(height-h)/2;
    LockRect scene={x,y,w,h},left={0,0,x,height},right={x+w,0,width-x-w,height};
    LockRect top={0,0,width,y},bottom={0,y+h,width,height-y-h};
    frame.scene=scene;frame.edge[LockLeft]=left;frame.edge[LockRight]=right;
    frame.edge[LockTop]=top;frame.edge[LockBottom]=bottom;
    return frame;
}
