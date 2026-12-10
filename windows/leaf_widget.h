#pragma once
#include "../shared/leaf_geometry.h"
#include <windowsx.h>

static const wchar_t *leafClass=L"WallCalendar2027.DesktopLeaf";
static const UINT RestoreLeafPosition=WM_APP+20;
static const UINT LeafPositionChanged=WM_APP+21;
static const wchar_t *dateNavigationClass=L"Bubu.December.DateNavigation";
enum LeafTimer : UINT_PTR { DragTimer=1, DesktopLayerTimer };
static const int placementPrecision=1000000;
struct SavedLeaf {
    DWORD version;
    int x,y,size;
    wchar_t display[CCHDEVICENAME];
};
static struct {
    HWND hwnd;
    Gdiplus::Bitmap *picture;
    Gdiplus::Bitmap *browsed; // Borrowed from the date navigation controller.
    HWND layoutOwner;
    bool hovering,dragging;
    int corner;
    POINT startPointer;
    HMONITOR startMonitor;
    LeafBox startBox;
    LeafPlacement startPlace;
} leaf={};

static MONITORINFOEXW MonitorInfo(HMONITOR monitor) {
    MONITORINFOEXW info={}; info.cbSize=sizeof(info);
    GetMonitorInfoW(monitor,&info);
    return info;
}
static LeafBox ScreenBox(RECT r) {
    return {(double)r.left,(double)r.top,(double)(r.right-r.left),(double)(r.bottom-r.top)};
}
struct LeafDisplaySearch { const wchar_t *name; HMONITOR match; };
static BOOL CALLBACK MatchLeafDisplay(HMONITOR monitor,HDC,LPRECT,LPARAM param) {
    auto *s=(LeafDisplaySearch *)param;
    MONITORINFOEXW info=MonitorInfo(monitor);
    if(!lstrcmpiW(info.szDevice,s->name)) {s->match=monitor;return FALSE;}
    return TRUE;
}
static int LeafDpi(HWND h) {
    typedef UINT (WINAPI *QueryDpi)(HWND);
    auto query=(QueryDpi)GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow");
    if(query && h) {UINT d=query(h);if(d) return (int)d;}
    HDC dc=GetDC(nullptr);int d=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(nullptr,dc);
    return d>0?d:96;
}
struct DesktopHostSearch { DWORD shellProcess; HWND host,view; };
static BOOL CALLBACK FindDesktopWorker(HWND top,LPARAM param) {
    auto *search=(DesktopHostSearch *)param;
    wchar_t name[32];DWORD pid=0;
    GetWindowThreadProcessId(top,&pid);
    if(pid!=search->shellProcess || !IsWindowVisible(top) ||
       !GetClassNameW(top,name,32) || lstrcmpW(name,L"WorkerW")) return TRUE;
    HWND view=FindWindowExW(top,nullptr,L"SHELLDLL_DefView",nullptr);
    if(!IsWindowVisible(view)) return TRUE;
    search->host=top;search->view=view;
    return FALSE;
}
static HWND DesktopIconHost(HWND shell) {
    if(!shell || shell==GetDesktopWindow()) return nullptr;
    if(IsWindowVisible(FindWindowExW(shell,nullptr,L"SHELLDLL_DefView",nullptr))) return shell;
    // Reuse a live icon view. Enumerate the shell's windows again when it is replaced.
    static DesktopHostSearch worker={};
    DWORD pid=0;GetWindowThreadProcessId(shell,&pid);
    if(worker.host && worker.shellProcess==pid && GetParent(worker.view)==worker.host &&
       IsWindowVisible(worker.view)) return worker.host;
    worker={pid,nullptr,nullptr};
    EnumWindows(FindDesktopWorker,(LPARAM)&worker);
    if(worker.host) return worker.host;
    return IsWindowVisible(shell)?shell:nullptr;
}
static bool KeepLeafOnDesktop(HWND h) {
    // A desktop refresh can put the icon host above a still-visible calendar.
    // Insert just ahead of that host, leaving application windows above both.
    if(IsIconic(h)) ShowWindow(h,SW_SHOWNOACTIVATE);
    HWND host=DesktopIconHost(GetShellWindow());
    HWND previous=host?GetWindow(host,GW_HWNDPREV):nullptr;
    // All our paper controls share the desktop band. Leave their relative order intact.
    for(HWND peer=previous;peer;peer=GetWindow(peer,GW_HWNDPREV)) {
        if(peer==h && IsWindowVisible(h)) return true;
        DWORD pid=0;wchar_t name[64];GetWindowThreadProcessId(peer,&pid);
        if(pid!=GetCurrentProcessId() || !GetClassNameW(peer,name,64) ||
           (lstrcmpW(name,leafClass) && lstrcmpW(name,dateNavigationClass))) break;
    }
    HWND after=HWND_BOTTOM;
    bool inPlace=host?previous==h:!GetWindow(h,GW_HWNDNEXT);
    if(host && !inPlace)
        after=previous && !(GetWindowLongPtrW(previous,GWL_EXSTYLE)&WS_EX_TOPMOST)?previous:HWND_TOP;
    if(inPlace && IsWindowVisible(h)) return true;
    UINT flags=SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_NOMOVE|SWP_NOSIZE|SWP_SHOWWINDOW;
    return SetWindowPos(h,after,0,0,0,0,flags|(inPlace?SWP_NOZORDER:0))!=FALSE;
}
static bool PlaceLeaf(HWND h,LeafBox box) {
    int x=(int)(box.x+(box.x<0?-.5:.5)),y=(int)(box.y+(box.y<0?-.5:.5));
    return SetWindowPos(h,nullptr,x,y,(int)box.w,(int)box.h,SWP_NOACTIVATE|SWP_NOZORDER)!=FALSE;
}
static bool RecallLeaf(HWND h) {
    POINT origin={};
    HMONITOR monitor=MonitorFromPoint(origin,MONITOR_DEFAULTTOPRIMARY);
    LeafPlacement place=InitialLeafPlacement;
    SavedLeaf saved={};DWORD size=sizeof(saved);
    wchar_t profile[MAX_PATH];
    bool found=PortableBuild ? PortableProfile(profile) && GetPrivateProfileStructW(L"Calendar",L"LeafPlacement",&saved,sizeof(saved),profile)
        : RegGetValueW(HKEY_CURRENT_USER,settingsKey,L"LeafPlacement",RRF_RT_REG_BINARY,nullptr,&saved,&size)==ERROR_SUCCESS && size==sizeof(saved);
    if(found && saved.version==1 && saved.size>0 && saved.size<=placementPrecision) {
        saved.display[CCHDEVICENAME-1]=0;
        LeafDisplaySearch search={saved.display,nullptr};
        EnumDisplayMonitors(nullptr,nullptr,MatchLeafDisplay,(LPARAM)&search);
        if(search.match) monitor=search.match;
        place={(double)saved.x/placementPrecision,(double)saved.y/placementPrecision,(double)saved.size/placementPrecision};
    }
    MONITORINFOEXW info=MonitorInfo(monitor);
    return !IsRectEmpty(&info.rcWork) &&
        PlaceLeaf(h,LeafRestore(ScreenBox(info.rcWork),place,MulDiv(84,LeafDpi(h),96)));
}
static void RememberLeaf(HWND h) {
    MONITORINFOEXW info=MonitorInfo(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST));
    RECT r;
    if(IsRectEmpty(&info.rcWork) || !GetWindowRect(h,&r)) return;
    LeafPlacement p=LeafRemember(ScreenBox(r),ScreenBox(info.rcWork));
    SavedLeaf saved={1,(int)(p.x*placementPrecision+.5),(int)(p.y*placementPrecision+.5),(int)(p.size*placementPrecision+.5)};
    StringCchCopyW(saved.display,CCHDEVICENAME,info.szDevice);
    if(PortableBuild) {
        wchar_t profile[MAX_PATH];
        if(PortableProfile(profile)) WritePrivateProfileStructW(L"Calendar",L"LeafPlacement",&saved,sizeof(saved),profile);
    } else RegSetKeyValueW(HKEY_CURRENT_USER,settingsKey,L"LeafPlacement",REG_BINARY,&saved,sizeof(saved));
}
static int CornerAt(HWND h,POINT local) {
    RECT r;GetClientRect(h,&r);
    return LeafCorner(local.x,local.y,r.right,r.bottom,MulDiv(17,LeafDpi(h),96));
}
static void DragLeaf(HWND h,POINT p) {
    if(!leaf.dragging) return;
    HMONITOR monitor=leaf.corner?leaf.startMonitor:MonitorFromPoint(p,MONITOR_DEFAULTTONEAREST);
    MONITORINFOEXW info=MonitorInfo(monitor);
    if(IsRectEmpty(&info.rcWork)) return;
    LeafBox work=ScreenBox(info.rcWork), start=leaf.startBox, result;
    int minimum=MulDiv(84,LeafDpi(h),96);
    if(leaf.corner) result=LeafResize(start,work,leaf.corner,p.x-leaf.startPointer.x,p.y-leaf.startPointer.y,minimum);
    else {
        double w=LeafRestore(work,leaf.startPlace,minimum).w;
        result=LeafFit(work,p.x-(leaf.startPointer.x-start.x)*w/start.w,
                       p.y-(leaf.startPointer.y-start.y)*w/start.w,w,minimum);
    }
    PlaceLeaf(h,result);
}
static void FinishLeafDrag(HWND h,bool remember=true) {
    if(!leaf.dragging) return;
    leaf.dragging=false;KillTimer(h,DragTimer);
    if(GetCapture()==h) ReleaseCapture();
    if(remember) {
        RememberLeaf(h);
        KeepLeafOnDesktop(h);
    }
    InvalidateRect(h,nullptr,FALSE);
}
static void DrawLeaf(HWND h,HDC dc) {
    using namespace Gdiplus;
    RECT r;GetClientRect(h,&r);
    {
        Graphics g(dc);g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        Bitmap *picture=leaf.browsed?leaf.browsed:leaf.picture;
        if(picture) g.DrawImage(picture,Rect(0,0,r.right,r.bottom));
        if(leaf.hovering || leaf.dragging) {
            int pad=MulDiv(4,LeafDpi(h),96), length=pad*2+2;
            Pen edge(Color(245,29,86,67),(REAL)(pad*.45)),white(Color(235,255,255,255),(REAL)(pad*.85));
            for(int k=0;k<4;k++) {
                int x=k&1?r.right-pad:pad,y=k&2?r.bottom-pad:pad;
                Point points[3]={{x+(k&1?-length:length),y},{x,y},{x,y+(k&2?-length:length)}};
                g.DrawLines(&white,points,3);g.DrawLines(&edge,points,3);
            }
        }
    }
}
static LRESULT CALLBACK LeafProc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    switch(msg) {
    case WM_WINDOWPOSCHANGED: {
        const WINDOWPOS *pos=(const WINDOWPOS *)l;
        if(leaf.layoutOwner && ((pos->flags&(SWP_NOMOVE|SWP_NOSIZE))!=(SWP_NOMOVE|SWP_NOSIZE)))
            PostMessageW(leaf.layoutOwner,LeafPositionChanged,0,0);
        break;
    }
    case WM_ERASEBKGND:return 1;
    case WM_PAINT: {PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);DrawLeaf(h,dc);EndPaint(h,&ps);return 0;}
    case WM_PRINTCLIENT:DrawLeaf(h,(HDC)w);return 0;
    case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
    case WM_SETCURSOR: {
        POINT p;if(!GetCursorPos(&p)) break;
        ScreenToClient(h,&p);int c=leaf.dragging?leaf.corner:CornerAt(h,p);
        SetCursor(LoadCursorW(nullptr,!c?IDC_SIZEALL:((c==(LeafLeft|LeafTop) || c==(LeafRight|LeafBottom))?IDC_SIZENWSE:IDC_SIZENESW)));
        return TRUE;
    }
    case WM_LBUTTONDOWN: {
        POINT local={GET_X_LPARAM(l),GET_Y_LPARAM(l)};
        RECT r;leaf.startPointer=local;
        if(!GetWindowRect(h,&r) || !ClientToScreen(h,&leaf.startPointer)) return 0;
        leaf.startMonitor=MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST);
        MONITORINFOEXW info=MonitorInfo(leaf.startMonitor);
        if(IsRectEmpty(&info.rcWork)) return 0;
        leaf.startBox=ScreenBox(r);leaf.startPlace=LeafRemember(leaf.startBox,ScreenBox(info.rcWork));
        leaf.corner=CornerAt(h,local);
        leaf.dragging=true;SetCapture(h);SetTimer(h,DragTimer,16,nullptr);return 0;
    }
    case WM_MOUSEMOVE: {
        if(!leaf.hovering) {
            leaf.hovering=true;TRACKMOUSEEVENT track={sizeof(track),TME_LEAVE,h,0};
            TrackMouseEvent(&track);InvalidateRect(h,nullptr,FALSE);
        }
        if(leaf.dragging) {POINT p={GET_X_LPARAM(l),GET_Y_LPARAM(l)};if(ClientToScreen(h,&p)) DragLeaf(h,p);}
        return 0;
    }
    case WM_LBUTTONUP: {
        if(leaf.dragging) {
            POINT p={GET_X_LPARAM(l),GET_Y_LPARAM(l)};if(ClientToScreen(h,&p)) DragLeaf(h,p);
            FinishLeafDrag(h);
        }
        return 0;
    }
    case WM_TIMER:
        if(w==DesktopLayerTimer && !leaf.dragging) KeepLeafOnDesktop(h);
        if(w==DragTimer && leaf.dragging) {
            if(!(GetAsyncKeyState(VK_LBUTTON)&0x8000)) FinishLeafDrag(h);
            else {POINT p;if(GetCursorPos(&p)) DragLeaf(h,p);}
        }
        return 0;
    case WM_CAPTURECHANGED:case WM_CANCELMODE:FinishLeafDrag(h);return 0;
    case WM_MOUSELEAVE:leaf.hovering=false;InvalidateRect(h,nullptr,FALSE);return 0;
    case WM_DPICHANGED:
        if(!leaf.dragging) PostMessageW(h,RestoreLeafPosition,0,0);
        return 0;
    case RestoreLeafPosition:
        if(!leaf.dragging) RecallLeaf(h);
        return 0;
    case WM_NCDESTROY:
        if(leaf.hwnd==h) {leaf.hwnd=nullptr;leaf.dragging=false;leaf.hovering=false;}
        break;
    }
    return DefWindowProcW(h,msg,w,l);
}

static HWND CreateLeaf(HINSTANCE instance) {
    WNDCLASSW wc={};wc.hInstance=instance;wc.lpfnWndProc=LeafProc;wc.lpszClassName=leafClass;
    wc.hCursor=LoadCursorW(nullptr,IDC_SIZEALL);
    if(!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) return nullptr;
    // Own the window so Explorer cannot repaint over it as an icon-view child
    // or destroy it when replacing the desktop view.
    return CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,leafClass,L"卜卜桌面万年历",
        WS_POPUP,0,0,240,320,nullptr,nullptr,instance,nullptr);
}
static bool PresentLeaf(HINSTANCE instance,const wchar_t *day) {
    if(!IsWindow(leaf.hwnd)) {
        leaf.hwnd=CreateLeaf(instance);
        if(!leaf.hwnd) return false;
        if(!RecallLeaf(leaf.hwnd) || !SetTimer(leaf.hwnd,DesktopLayerTimer,1000,nullptr) ||
           !KeepLeafOnDesktop(leaf.hwnd)) {
            DestroyWindow(leaf.hwnd);
            return false;
        }
    } else if(!KeepLeafOnDesktop(leaf.hwnd)) return false;
    wchar_t title[64];StringCchPrintfW(title,64,L"%s · 卜卜桌面万年历",day);
    SetWindowTextW(leaf.hwnd,title);
    return true;
}
static bool ShowLeaf(HINSTANCE instance,Gdiplus::Bitmap *picture,const wchar_t *day) {
    if(!picture || !PresentLeaf(instance,day)) return false;
    delete leaf.picture;leaf.picture=picture;
    InvalidateRect(leaf.hwnd,nullptr,FALSE);
    return true;
}
static void HideLeaf(bool remember=true) {
    if(IsWindow(leaf.hwnd)) { FinishLeafDrag(leaf.hwnd,remember);DestroyWindow(leaf.hwnd); }
    delete leaf.picture;leaf.picture=nullptr;
}
