#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../shared/desktop_paper.h"
#include "../shared/date_navigation.h"
#include "../shared/leaf_geometry.h"
#include "../shared/lock_scene.h"

static void desktop(int w,int h) {
    PaperLayout paper=LayoutDesktopPaper(w,h);
    assert(paper.count>0 && paper.count<=13);
    for(int i=0;i<paper.count;i++) {
        PaperSlice r=paper.slices[i];
        assert(r.w>0 && r.h>0 && r.x>=0 && r.y>=0 && r.x+r.w<=w && r.y+r.h<=h);
        for(int k=0;k<i;k++) {
            PaperSlice q=paper.slices[k];
            assert(r.x+r.w<=q.x || q.x+q.w<=r.x || r.y+r.h<=q.y || q.y+q.h<=r.y);
        }
    }
    // The date sheet, month and lyric each belong to one proportionally scaled slice.
    for(unsigned k=0;k<sizeof DesktopRegions/sizeof *DesktopRegions;k++) {
        DesktopRegion tile=DesktopRegions[k];int found=0;
        for(int i=0;i<paper.count;i++) {
            PaperSlice r=paper.slices[i];
            if(tile.x<r.sx || tile.y<r.sy || tile.x+tile.width>r.sx+r.sw || tile.y+tile.height>r.sy+r.sh) continue;
            assert(fabs((double)r.w*r.sh-(double)r.h*r.sw)<=r.sh+r.sw);
            if(k==DesktopLeafIndex) {
                double cx=r.x+(tile.x-r.sx+tile.width*.5)*r.w/r.sw;
                double cy=r.y+(tile.y-r.sy+tile.height*.5)*r.h/r.sh;
                assert(cx>w*.5 && cy>h*.5);
            }
            found++;
        }
        assert(found==1);
    }
}

static void lock_frame(int w,int h) {
    for(int aspect=0;aspect<2;aspect++) {
        LockFrameLayout frame=LockLayout(w,h,aspect);
        LockRect original=frame.scene;
        int sourceH=aspect?2000:1800;
        assert(fabs((double)original.w*sourceH-(double)original.h*3200)<=1600);
        assert(original.x>=0 && original.y>=0 && original.x+original.w<=w && original.y+original.h<=h);
        long long area=(long long)original.w*original.h;
        for(int i=0;i<4;i++) {
            LockRect r=frame.edge[i];
            assert(r.x>=0 && r.y>=0 && r.w>=0 && r.h>=0 && r.x+r.w<=w && r.y+r.h<=h);
            if(r.w && r.h) {
                assert(r.x+r.w<=original.x || original.x+original.w<=r.x ||
                       r.y+r.h<=original.y || original.y+original.h<=r.y);
                area+=(long long)r.w*r.h;
            }
        }
        assert(area==(long long)w*h);
    }
}

static void lock_patches(void) {
    for(int scene=0;scene<4;scene++) for(int aspect=0;aspect<2;aspect++) {
        const ImagePatch *patches=LockAreas[scene][aspect];
        for(int i=0;i<LockPatchCount;i++) {
            ImagePatch r=patches[i];
            assert(r.w>0 && r.h>0 && r.x>=0 && r.x+r.w<=3200 && r.y>=0 && r.y+r.h<=(aspect?2000:1800));
            assert(r.sw>0 && r.sh>0 && r.sx>=0 && r.sx+r.sw<=LockSheetWidth && r.sy>=0 && r.sy+r.sh<=LockSheetHeight);
            for(int k=0;k<i;k++) {
                ImagePatch q=patches[k];
                assert(r.sx+r.sw<=q.sx || q.sx+q.sw<=r.sx || r.sy+r.sh<=q.sy || q.sy+q.sh<=r.sy);
            }
        }
    }
}

static void edge_colours(void) {
    unsigned char palette[16][3],rgb[3];
    for(int i=0;i<16;i++) {palette[i][0]=i*16;palette[i][1]=240-i*16;palette[i][2]=98;}
    int last=-1;
    for(int x=0;x<3840;x++) {
        LockBandColor(palette,x,3840,rgb);
        assert(rgb[0]>=last && rgb[0]+rgb[1]>=240 && rgb[0]+rgb[1]<=241 && rgb[2]==98);
        last=rgb[0];
    }
    LockBandColor(palette,0,3840,rgb);assert(rgb[0]==0 && rgb[1]==240);
    LockBandColor(palette,3839,3840,rgb);assert(rgb[0]==240 && rgb[1]==0);
}

static void within_bounds(LeafBox page,LeafBox work) {
    assert(page.w>0 && page.h>0);
    assert(page.x>=work.x-.001 && page.y>=work.y-.001);
    assert(page.x+page.w<=work.x+work.w+.001 && page.y+page.h<=work.y+work.h+.001);
}

static void inside(LeafBox page,LeafBox work) {
    within_bounds(page,work);assert(fabs(page.w*4-page.h*3)<.001);
}

static void draggable_page(int w,int h,int dpi) {
    LeafBox work={-w,-h/3.,w,h-48*dpi/96.};
    LeafPlacement saved[]={{0,0,.01},{1,1,1},{.5,.5,.45},{1.2,-.5,NAN},InitialLeafPlacement};
    int minimum=84*dpi/96;
    for(unsigned i=0;i<sizeof saved/sizeof *saved;i++) {
        LeafBox p=LeafRestore(work,saved[i],minimum);inside(p,work);
        LeafPlacement remembered=LeafRemember(p,work);
        LeafBox primary={0,0,1280,680},fallback=LeafRestore(primary,remembered,84);
        inside(fallback,primary);
        LeafBox back=LeafRestore(work,remembered,minimum);
        assert(fabs(p.x-back.x)<.001 && fabs(p.y-back.y)<.001 && p.w==back.w);
        int corners[]={LeafLeft|LeafTop,LeafRight|LeafTop,LeafLeft|LeafBottom,LeafRight|LeafBottom};
        for(int k=0;k<4;k++) {
            inside(LeafResize(p,work,corners[k],-2*w,-2*h,minimum),work);
            inside(LeafResize(p,work,corners[k],2*w,2*h,minimum),work);
        }
    }
}

static void date_targets(int width,int height) {
    PaperLayout layout=LayoutDesktopPaper(width,height);
    LeafBox page=CalendarTile(&layout,DesktopLeafIndex), month=CalendarTile(&layout,1);
    LeafBox safe={0,0,width,height};assert(page.w>0 && month.w>0);
    for(int n=1;n<=31;n++) {
        LeafBox cell=CalendarCell(month,n);within_bounds(cell,safe);
        assert(CalendarHit(month,cell.x+cell.w/2,cell.y+cell.h/2)==n);
    }
    assert(CalendarHit(month,month.x+month.w*.06,month.y+month.h*.39)==0);
    for(int a=NavPicker;a<=NavPrevious;a++)within_bounds(CalendarButton(page,safe,1,a,0,1),safe);
    within_bounds(CalendarPopup(page,safe,2),safe);
}

int main(void) {
    const int displays[][2]={{800,600},{1024,600},{1024,768},{1280,720},{1280,1024},
        {1366,768},{1512,982},{1920,1080},{1920,1200},{2160,1440},{2560,1440},
        {3024,1964},{3200,2000},{3440,1440},{3840,1080},{3840,2160},{5120,1440},
        {5120,2880},{6016,3384},{7680,2160},{7680,4320},{1200,1200},{3001,1876}};
    const int factors[]={96,120,144,168,192,240,288};
    for(unsigned i=0;i<sizeof displays/sizeof *displays;i++) for(int turn=0;turn<2;turn++) {
        int w=displays[i][turn],h=displays[i][1-turn];
        desktop(w,h);lock_frame(w,h);date_targets(w,h);
        for(unsigned d=0;d<sizeof factors/sizeof *factors;d++) draggable_page(w,h,factors[d]);
    }
    assert(!LayoutDesktopPaper(0,0).count && !LockLayout(0,0,0).scene.w);
    assert(SceneForDate(2026,11,30)==-1 && SceneForDate(2028,1,1)==-1 && SceneForDate(2027,2,29)==-1);
    assert(sizeof LockRotation==31 && SceneForDate(2026,12,31)==LockRotation[30]);
    assert(SceneForDate(2027,1,1)==-1 && SceneForDate(2027,12,31)==-1);
    lock_patches();
    CalendarBrowse browse={0,0};CalendarSetToday(&browse,10);assert(browse.selected==10);
    browse.selected=31;assert(!CalendarTarget(browse,NavNext));CalendarSetToday(&browse,10);assert(browse.selected==31);
    assert(CalendarTarget(browse,NavToday)==10);browse.selected=1;assert(!CalendarTarget(browse,NavPrevious));
    CalendarSetToday(&browse,11);assert(browse.selected==11);CalendarSetToday(&browse,0);assert(!CalendarTarget(browse,1));
    edge_colours();
    puts("Display layouts, seven scale factors, saved page positions and edition boundaries passed.");
    return 0;
}
