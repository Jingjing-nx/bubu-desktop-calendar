#pragma once
#include "../shared/date_navigation.h"

static const UINT BrowseDateMessage=WM_APP+22;
struct NavigationDisplay {
    NavigationDisplay *next;
    HMONITOR monitor;
    HWND controls,overlay;
    RECT monitorRect;
    LeafBox safe,paper,month;
    CalendarBrowse shown;
    double unit;
    bool widget,popup,seen;
    int pressed;
};
static NavigationDisplay *navigationDisplays;
static CalendarBrowse browse={};
static Gdiplus::Bitmap *browsePage,*browseMonth;
static bool datePickerOpen;
static const int navActions[]={NavPrevious,NavNext,NavToday,NavPicker};

static RECT DateRect(LeafBox b) {
    RECT r={PaperPixel(b.x),PaperPixel(b.y),PaperPixel(b.x+b.w),PaperPixel(b.y+b.h)};return r;
}
static bool DateActionVisible(const NavigationDisplay &s,int action) {
    return (action!=NavPicker || s.widget) && (action!=NavToday || s.shown.today!=s.shown.selected);
}
static LeafBox DateActionBox(const NavigationDisplay &s,int a) {
    return CalendarButton(s.paper,s.safe,s.unit,a,s.widget,s.shown.today!=s.shown.selected);
}
static int DateHit(const NavigationDisplay &s,int x,int y) {
    if(s.popup && CalendarContains(s.month,x,y)) return CalendarHit(s.month,x,y);
    for(int a:navActions) if(DateActionVisible(s,a) && CalendarContains(DateActionBox(s,a),x,y)) return a;
    return s.widget?0:CalendarHit(s.month,x,y);
}
static void AddDateShape(HRGN total,LeafBox box,bool round) {
    RECT r=DateRect(box);int h=r.bottom-r.top;
    HRGN piece=round?CreateRoundRectRgn(r.left,r.top,r.right+1,r.bottom+1,h,h):CreateRectRgnIndirect(&r);
    if(piece){CombineRgn(total,total,piece,RGN_OR);DeleteObject(piece);}
}
static void ShapeDateControls(NavigationDisplay &s) {
    HRGN region=CreateRectRgn(0,0,0,0);if(!region)return;
    if(s.popup) AddDateShape(region,s.month,false);
    else if(!s.widget) for(int i=1;i<=31;++i)AddDateShape(region,CalendarCell(s.month,i),false);
    for(int a:navActions)if(DateActionVisible(s,a))AddDateShape(region,DateActionBox(s,a),true);
    if(!SetWindowRgn(s.controls,region,FALSE))DeleteObject(region);
}
static Gdiplus::RectF DateDrawBox(LeafBox b) {
    return Gdiplus::RectF((float)b.x,(float)b.y,(float)b.w,(float)b.h);
}
static void DrawDateMonth(Gdiplus::Graphics &g,const NavigationDisplay &s) {
    using namespace Gdiplus;
    if(!browseMonth)return;
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.DrawImage(browseMonth,DateDrawBox(s.month));
    if(s.shown.selected!=s.shown.today){
        LeafBox cell=CalendarCell(s.month,s.shown.selected);
        Pen stroke(Color(255,0,101,65),(REAL)(1.5*s.unit));RectF ring=DateDrawBox(cell);
        ring.Inflate(-ring.Width*.15f,-ring.Height*.05f);g.DrawEllipse(&stroke,ring);
    }
}
static void DrawDateControls(HDC dc,const NavigationDisplay &s) {
    using namespace Gdiplus;Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
    if(!s.widget)DrawDateMonth(g,s);
    SolidBrush cream(Color(255,255,252,242));Pen edge(Color(255,111,151,125),REAL(s.unit));
    for(int action:navActions){
        if(!DateActionVisible(s,action))continue;
        RectF box=DateDrawBox(DateActionBox(s,action));bool arrow=action==NavPrevious||action==NavNext;
        bool enabled=!arrow||CalendarTarget(s.shown,action)!=0;Color ink=enabled?Color(255,24,77,53):Color(255,132,143,133);
        // The HWND region clips the cream background to the pill outline.
        g.FillRectangle(&cream,box);box.Inflate(-REAL(s.unit),-REAL(s.unit));
        if(arrow){
            g.DrawEllipse(&edge,box);float sign=action==NavPrevious?-1.f:1.f;
            float x=box.X+box.Width/2,y=box.Y+box.Height/2,n=box.Height*.15f;
            PointF points[]={{x-sign*n*.5f,y-n},{x+sign*n*.5f,y},{x-sign*n*.5f,y+n}};
            Pen pen(ink,REAL(2*s.unit));pen.SetLineJoin(LineJoinRound);g.DrawLines(&pen,points,3);
        }else{
            GraphicsPath path;float h=box.Height;
            path.AddArc(box.X,box.Y,h,h,90,180);path.AddArc(box.GetRight()-h,box.Y,h,h,270,180);path.CloseFigure();g.DrawPath(&edge,&path);
            Font font(L"Microsoft YaHei",REAL(12*s.unit),FontStyleRegular,UnitPixel);StringFormat f;
            f.SetAlignment(StringAlignmentCenter);f.SetLineAlignment(StringAlignmentCenter);SolidBrush text(ink);
            g.DrawString(action==NavToday?L"回到今天":L"选日期",-1,&font,box,&f,&text);
        }
    }
    if(s.popup)DrawDateMonth(g,s);
}
static void PaintDateSurface(HWND h,HDC dc,const NavigationDisplay &s,bool passive) {
    if(!passive){DrawDateControls(dc,s);return;}
    if(browsePage){RECT r;GetClientRect(h,&r);Gdiplus::Graphics g(dc);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);g.DrawImage(browsePage,Gdiplus::Rect(0,0,r.right,r.bottom));}
}
static void AboveDesktopPeer(HWND control,HWND below) {
    if(!IsWindowVisible(control)||!IsWindowVisible(below))return;
    for(HWND p=GetWindow(below,GW_HWNDPREV);p;p=GetWindow(p,GW_HWNDPREV))if(p==control)return;
    HWND previous=GetWindow(below,GW_HWNDPREV);
    SetWindowPos(control,previous?previous:HWND_TOP,0,0,0,0,SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_NOMOVE|SWP_NOSIZE);
}
static LRESULT CALLBACK DateWindowProc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    if(msg==WM_NCCREATE)SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)((CREATESTRUCTW *)l)->lpCreateParams);
    NavigationDisplay *s=(NavigationDisplay *)GetWindowLongPtrW(h,GWLP_USERDATA);
    if(!s)return DefWindowProcW(h,msg,w,l);
    bool passive=(GetWindowLongPtrW(h,GWL_EXSTYLE)&WS_EX_TRANSPARENT)!=0;
    switch(msg){
    case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
    case WM_NCHITTEST:if(passive)return HTTRANSPARENT;break;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{
        PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);
        PaintDateSurface(h,dc,*s,passive);
        EndPaint(h,&ps);return 0;}
    case WM_PRINTCLIENT:PaintDateSurface(h,(HDC)w,*s,passive);return 0;
    case WM_LBUTTONDOWN:
        s->pressed=DateHit(*s,GET_X_LPARAM(l),GET_Y_LPARAM(l));if(s->pressed)SetCapture(h);return 0;
    case WM_LBUTTONUP:{
        int action=DateHit(*s,GET_X_LPARAM(l),GET_Y_LPARAM(l)),down=s->pressed;s->pressed=0;
        if(GetCapture()==h)ReleaseCapture();
        if(action && action==down)PostMessageW(window,BrowseDateMessage,(WPARAM)action,s->shown.today);return 0;}
    case WM_CAPTURECHANGED:case WM_CANCELMODE:s->pressed=0;return 0;
    case WM_TIMER:
        if(s->overlay && IsWindowVisible(s->overlay))KeepLeafOnDesktop(s->overlay);
        KeepLeafOnDesktop(h);AboveDesktopPeer(h,s->widget?leaf.hwnd:s->overlay);return 0;
    }
    return DefWindowProcW(h,msg,w,l);
}
static HWND NewDateWindow(NavigationDisplay &s,bool passive,RECT r) {
    WNDCLASSW cls={};cls.hInstance=instance;cls.lpfnWndProc=DateWindowProc;cls.lpszClassName=dateNavigationClass;
    cls.hCursor=LoadCursorW(nullptr,IDC_HAND);
    if(!RegisterClassW(&cls) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return nullptr;
    DWORD ex=WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|(passive?(WS_EX_LAYERED|WS_EX_TRANSPARENT):0);
    HWND h=CreateWindowExW(ex,dateNavigationClass,passive?L"卜卜历页预览":L"卜卜万年历翻页",WS_POPUP,
                           r.left,r.top,r.right-r.left,r.bottom-r.top,nullptr,nullptr,instance,&s);
    if(h && passive)SetLayeredWindowAttributes(h,0,255,LWA_ALPHA);
    if(h && !passive)SetTimer(h,1,1000,nullptr);
    return h;
}
static void ReapDateDisplays(bool all) {
    NavigationDisplay **slot=&navigationDisplays;
    while(*slot){NavigationDisplay *s=*slot;
        if(!all && s->seen){slot=&s->next;continue;}
        if(s->controls)DestroyWindow(s->controls);if(s->overlay)DestroyWindow(s->overlay);
        *slot=s->next;HeapFree(GetProcessHeap(),0,s);
    }
}
static void ForgetBrowsedPicture() {
    leaf.browsed=nullptr;delete browsePage;browsePage=nullptr;
    if(leaf.hwnd)InvalidateRect(leaf.hwnd,nullptr,FALSE);
}
static void CloseDateNavigation() {
    ReapDateDisplays(true);leaf.layoutOwner=nullptr;datePickerOpen=false;browse={};
    if(browsePage)ForgetBrowsedPicture();delete browseMonth;browseMonth=nullptr;
}
static bool SameDateBox(LeafBox a,LeafBox b) {return a.x==b.x&&a.y==b.y&&a.w==b.w&&a.h==b.h;}
struct DateLayoutSettings {bool widget;double narrowest;};
static BOOL CALLBACK LayoutDateDisplay(HMONITOR monitor,HDC,LPRECT,LPARAM data) {
    const auto &config=*(const DateLayoutSettings *)data;
    if(config.widget && monitor!=MonitorFromWindow(leaf.hwnd,MONITOR_DEFAULTTONEAREST))return TRUE;
    MONITORINFOEXW info=MonitorInfo(monitor);RECT screen=info.rcMonitor,work=info.rcWork;
    if(IsRectEmpty(&screen))return TRUE;
    NavigationDisplay *s=navigationDisplays;while(s && s->monitor!=monitor)s=s->next;
    if(!s){s=(NavigationDisplay *)HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*s));if(!s)return TRUE;
        s->next=navigationDisplays;navigationDisplays=s;s->monitor=monitor;}
    s->seen=true;bool fresh=!s->controls;
    if(fresh){s->controls=NewDateWindow(*s,false,screen);if(!s->controls)return TRUE;}
    double unit=LeafDpi(s->controls)/96.;OffsetRect(&work,-screen.left,-screen.top);LeafBox safe=ScreenBox(work),paper={},month={};
    int w=screen.right-screen.left,h=screen.bottom-screen.top;
    if(config.widget){RECT rect;if(!GetWindowRect(leaf.hwnd,&rect))return TRUE;OffsetRect(&rect,-screen.left,-screen.top);
        paper=ScreenBox(rect);month=CalendarPopup(paper,safe,unit);
    }else{
        int drawn=config.narrowest>0?PaperPixel(config.narrowest*h):w;if(drawn>w)drawn=w;
        PaperLayout layout=LayoutDesktopPaper(drawn,h);paper=CalendarTile(&layout,DesktopLeafIndex);month=CalendarTile(&layout,1);
        paper.x+=(w-drawn)/2.;month.x+=(w-drawn)/2.;
    }
    bool popup=config.widget&&datePickerOpen;
    bool changed=fresh || !EqualRect(&screen,&s->monitorRect) || !SameDateBox(s->paper,paper)||!SameDateBox(s->month,month)||
        !SameDateBox(s->safe,safe)||s->unit!=unit||s->widget!=config.widget||s->popup!=popup||
        s->shown.selected!=browse.selected||s->shown.today!=browse.today;
    s->monitorRect=screen;s->paper=paper;s->month=month;s->safe=safe;s->shown=browse;s->unit=unit;s->widget=config.widget;s->popup=popup;
    if(!changed)return TRUE;
    wchar_t title[64];wsprintfW(title,L"卜卜万年历翻页 · 2026-12-%02d",browse.selected);SetWindowTextW(s->controls,title);
    SetWindowPos(s->controls,nullptr,screen.left,screen.top,w,h,SWP_NOACTIVATE|SWP_NOZORDER);
    ShapeDateControls(*s);
    bool showPage=!config.widget && browsePage;
    if(showPage){
        RECT rect=DateRect(paper);OffsetRect(&rect,screen.left,screen.top);
        if(!s->overlay)s->overlay=NewDateWindow(*s,true,rect);
        if(s->overlay){SetWindowPos(s->overlay,nullptr,rect.left,rect.top,rect.right-rect.left,rect.bottom-rect.top,SWP_NOZORDER|SWP_NOACTIVATE);
            KeepLeafOnDesktop(s->overlay);InvalidateRect(s->overlay,nullptr,FALSE);}
    }else if(s->overlay)ShowWindow(s->overlay,SW_HIDE);
    KeepLeafOnDesktop(s->controls);AboveDesktopPeer(s->controls,config.widget?leaf.hwnd:s->overlay);
    InvalidateRect(s->controls,nullptr,FALSE);return TRUE;
}
static BOOL CALLBACK NarrowestDateDisplay(HMONITOR,HDC,LPRECT r,LPARAM value) {
    if(r->bottom>r->top){
        double ratio=(double)(r->right-r->left)/(r->bottom-r->top),*n=(double *)value;if(*n==0||ratio<*n)*n=ratio;
    }
    return TRUE;
}
static void SyncDateNavigation() {
    wchar_t day[11];bool widget=running&&(activeSelection&CalendarContent)&&IsWindowVisible(leaf.hwnd);
    bool fixed=running&&(activeSelection&DesktopContent)&&(updates.completed&DesktopContent)&&!desktopRestricted;
    if((!widget&&!fixed)||!TodayKey(day)){CloseDateNavigation();return;}
    int today=StrToIntW(day+8);
    if(today!=browse.today){ForgetBrowsedPicture();delete browseMonth;browseMonth=nullptr;datePickerOpen=false;}
    CalendarSetToday(&browse,today);
    if(!browseMonth)browseMonth=DesktopTilePicture(day,1);
    if(!browseMonth){ReapDateDisplays(true);return;}
    if(!widget)datePickerOpen=false;
    leaf.layoutOwner=widget?window:nullptr;
    if(widget){wchar_t title[64],old[64];wsprintfW(title,L"2026-12-%02d · 卜卜桌面万年历",browse.selected);
        GetWindowTextW(leaf.hwnd,old,64);if(lstrcmpW(title,old))SetWindowTextW(leaf.hwnd,title);}
    if(leaf.browsed!=(widget?browsePage:nullptr)){leaf.browsed=widget?browsePage:nullptr;if(leaf.hwnd)InvalidateRect(leaf.hwnd,nullptr,FALSE);}
    DateLayoutSettings config={widget,0};
    if(!widget && !IsWindows8OrGreater())EnumDisplayMonitors(nullptr,nullptr,NarrowestDateDisplay,(LPARAM)&config.narrowest);
    for(NavigationDisplay *s=navigationDisplays;s;s=s->next)s->seen=false;
    EnumDisplayMonitors(nullptr,nullptr,LayoutDateDisplay,(LPARAM)&config);ReapDateDisplays(false);
}
static void ChooseBrowseDate(int action,int displayedToday) {
    wchar_t key[11];
    if(!running||!TodayKey(key)||StrToIntW(key+8)!=displayedToday||browse.today!=displayedToday){SyncDateNavigation();return;}
    if(action==NavPicker){datePickerOpen=!datePickerOpen;SyncDateNavigation();return;}
    int selected=CalendarTarget(browse,action);if(!selected)return;
    Gdiplus::Bitmap *picture=nullptr;
    if(selected!=browse.today){wsprintfW(key,L"2026-12-%02d",selected);picture=LeafPicture(key);if(!picture)return;}
    ForgetBrowsedPicture();browsePage=picture;browse.selected=selected;datePickerOpen=false;SyncDateNavigation();
}
