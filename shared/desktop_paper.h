#pragma once
#include "desktop_layout.h"

// All coordinates are measured from the top left of the approved 3200 × 2000 artwork.
// The seams cross blank paper or straight borders. Date, lyric and illustration pixels
// stay together and retain their proportions.
enum { NoteColumnEnd=1048, NotesEnd=2080, NotesTop=443, QuoteTop=1696, MonthBottom=726 };
typedef struct { int sx,sy,sw,sh,x,y,w,h; } PaperSlice;
typedef struct { int count; PaperSlice slices[13]; } PaperLayout;

static inline double PaperMin(double a,double b) { return a<b?a:b; }
static inline int PaperPixel(double value) { return (int)(value+.5); }

static inline void AddPaperSlice(PaperLayout *layout,int sx,int sy,int sw,int sh,
                                 double x,double y,double w,double h) {
    int left=PaperPixel(x),top=PaperPixel(y);
    int width=PaperPixel(x+w)-left,height=PaperPixel(y+h)-top;
    if(width>0 && height>0) {
        PaperSlice slice={sx,sy,sw,sh,left,top,width,height};
        layout->slices[layout->count++]=slice;
    }
}

static inline void WidenPaperBand(PaperLayout *layout,int left,int right,int top,int bottom,
                                  int seam,double scale,double offset,double extra) {
    int edges[]={left,seam,seam+8,right};
    for(int i=0;i<3;i++) {
        int w=edges[i+1]-edges[i];
        AddPaperSlice(layout,edges[i],top,w,bottom-top,edges[i]*scale+offset+(i==2?extra:0),
                      top*scale,w*scale+(i==1?extra:0),(bottom-top)*scale);
    }
}

static inline void LayoutNotePanels(PaperLayout *layout,double scale,double extraWidth,double extraHeight) {
    if(extraWidth>.001) {
        double half=extraWidth/2;
        AddPaperSlice(layout,0,0,NoteColumnEnd,NotesTop,half/2,0,NoteColumnEnd*scale,NotesTop*scale);
        AddPaperSlice(layout,NoteColumnEnd,0,NotesEnd-NoteColumnEnd,NotesTop,NoteColumnEnd*scale+1.5*half,0,
                      (NotesEnd-NoteColumnEnd)*scale,NotesTop*scale);
        WidenPaperBand(layout,0,NoteColumnEnd,NotesTop,QuoteTop,680,scale,0,half);
        WidenPaperBand(layout,NoteColumnEnd,NotesEnd,NotesTop,QuoteTop,1664,scale,half,half);
        WidenPaperBand(layout,0,NotesEnd,QuoteTop,DesktopHeight,1648,scale,0,extraWidth);
    } else if(extraHeight>.001) {
        int edges[]={0,786,794,1360,1368,DesktopHeight};
        double y=0;
        for(int i=0;i<5;i++) {
            int h=edges[i+1]-edges[i];
            double height=h*scale+((i==1 || i==3)?extraHeight/2:0);
            AddPaperSlice(layout,0,edges[i],NotesEnd,h,0,y,NotesEnd*scale,height);
            y+=height;
        }
    } else AddPaperSlice(layout,0,0,NotesEnd,DesktopHeight,0,0,NotesEnd*scale,DesktopHeight*scale);
}

static inline PaperLayout LayoutDesktopPaper(int width,int height) {
    PaperLayout layout={0};
    if(width<=0 || height<=0) return layout;
    if((long long)width*DesktopHeight==(long long)height*DesktopWidth) {
        AddPaperSlice(&layout,0,0,DesktopWidth,DesktopHeight,0,0,width,height);
        return layout;
    }
    const int sideWidth=DesktopWidth-NotesEnd,leafHeight=DesktopHeight-MonthBottom;
    double scale,monthX,monthY;
    if(height>width) {
        // Stack the notes above the two calendar cards on a rotated monitor.
        scale=PaperMin((double)width/(2*sideWidth),(double)height/(DesktopHeight+leafHeight));
        double notesHeight=height-leafHeight*scale;
        double notesScale=PaperMin((double)width/NotesEnd,notesHeight/DesktopHeight);
        LayoutNotePanels(&layout,notesScale,width-NotesEnd*notesScale,notesHeight-DesktopHeight*notesScale);
        monthX=(width/2.0-sideWidth*scale)/2;
        monthY=notesHeight+(leafHeight-MonthBottom)*scale/2;
    } else {
        scale=PaperMin((double)width/DesktopWidth,(double)height/DesktopHeight);
        double extraHeight=height-DesktopHeight*scale;
        LayoutNotePanels(&layout,scale,width-DesktopWidth*scale,extraHeight);
        monthX=width-sideWidth*scale; monthY=extraHeight/4;
    }
    AddPaperSlice(&layout,NotesEnd,0,sideWidth,MonthBottom,monthX,monthY,sideWidth*scale,MonthBottom*scale);
    AddPaperSlice(&layout,NotesEnd,MonthBottom,sideWidth,leafHeight,width-sideWidth*scale,height-leafHeight*scale,
                  sideWidth*scale,leafHeight*scale);
    return layout;
}
