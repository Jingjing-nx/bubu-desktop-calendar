// Interactive Win32 regression. Run in an isolated desktop with the Windows SDK or MinGW.
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <strsafe.h>
#include <stdio.h>
#include "../windows/package_paths.h"

static wchar_t settingsKey[100];
static HWND fixtureShell;
// Substitute only Explorer's root. Window order, input, painting and timers use USER32.
#define GetShellWindow() fixtureShell
#include "../windows/leaf_widget.h"
#undef GetShellWindow

static void Check(bool ok,const char *what) {
    if(!ok) {fprintf(stderr,"FAIL: %s (Win32 %lu)\n",what,GetLastError());exit(1);}
}
static HWND Box(const wchar_t *name,HWND parent,RECT area,HBRUSH color) {
    WNDCLASSW cls={};cls.hInstance=GetModuleHandleW(nullptr);cls.lpfnWndProc=DefWindowProcW;
    cls.lpszClassName=name;cls.hbrBackground=color;
    Check(RegisterClassW(&cls) || GetLastError()==ERROR_CLASS_ALREADY_EXISTS,"register fixture");
    HWND h=CreateWindowExW(parent?0:WS_EX_TOOLWINDOW,name,L"",parent?WS_CHILD|WS_VISIBLE:WS_POPUP,
        area.left,area.top,area.right-area.left,area.bottom-area.top,parent,nullptr,cls.hInstance,nullptr);
    Check(h!=nullptr,"create fixture");
    if(!parent) SetWindowPos(h,HWND_BOTTOM,0,0,0,0,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE|SWP_SHOWWINDOW);
    return h;
}
static void Pump(DWORD time) {
    DWORD start=GetTickCount();MSG msg;
    do {
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {TranslateMessage(&msg);DispatchMessageW(&msg);}
        Sleep(10);
    } while(GetTickCount()-start<time);
}
static RECT Bounds(HWND h) {RECT r={};Check(GetWindowRect(h,&r),"window bounds");return r;}
static HWND Hit(POINT p) {return GetAncestor(WindowFromPoint(p),GA_ROOT);}
static void Drag(UINT message,POINT p) {
    ScreenToClient(leaf.hwnd,&p);
    SendMessageW(leaf.hwnd,message,message==WM_LBUTTONUP?0:MK_LBUTTON,MAKELPARAM(p.x,p.y));
}
int main() {
    StringCchPrintfW(settingsKey,100,L"Software\\BubuLeafRegression-%lu",GetCurrentProcessId());
    ULONG_PTR token;Gdiplus::GdiplusStartupInput input;
    Check(Gdiplus::GdiplusStartup(&token,&input,nullptr)==Gdiplus::Ok,"GDI+");
    RECT work={};Check(SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0),"work area");
    RECT area={work.left+5,work.top+5,work.left+355,work.top+305},client={0,0,350,300};
    HBRUSH gray=(HBRUSH)GetStockObject(GRAY_BRUSH);
    fixtureShell=Box(L"BubuTestShell",nullptr,area,gray);
    HWND icons=Box(L"SHELLDLL_DefView",fixtureShell,client,gray);
    Check(DesktopIconHost(fixtureShell)==fixtureShell,"icon view directly in shell");
    DestroyWindow(icons);
    HWND worker=Box(L"WorkerW",nullptr,area,gray);
    icons=Box(L"SHELLDLL_DefView",worker,client,gray);
    SetWindowPos(worker,HWND_TOP,0,0,0,0,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE);
    Check(DesktopIconHost(fixtureShell)==worker,"icon view in Explorer's WorkerW");
    auto *picture=new Gdiplus::Bitmap(24,32);
    {Gdiplus::Graphics draw(picture);draw.Clear(Gdiplus::Color(255,233,93,13));}
    HINSTANCE app=GetModuleHandleW(nullptr);
    Check(ShowLeaf(app,picture,L"2026-12-08"),"show calendar");
    Check(!GetParent(leaf.hwnd) && !(GetWindowLongPtrW(leaf.hwnd,GWL_STYLE)&WS_CHILD),"independent surface");
    Check(PlaceLeaf(leaf.hwnd,{(double)work.left+22,(double)work.top+25,120,160}),"place");
    RECT first=Bounds(leaf.hwnd);
    POINT middle={first.left+60,first.top+80},moved={middle.x+32,middle.y+15};
    Drag(WM_LBUTTONDOWN,middle);Drag(WM_MOUSEMOVE,moved);Drag(WM_LBUTTONUP,moved);
    RECT r=Bounds(leaf.hwnd);
    Check(r.left==first.left+32 && r.top==first.top+15 && Hit(moved)==leaf.hwnd,"drop stays visible");
    POINT corner={r.right-2,r.bottom-2},larger={corner.x+21,corner.y+28};
    Drag(WM_LBUTTONDOWN,corner);Drag(WM_MOUSEMOVE,larger);Drag(WM_LBUTTONUP,larger);
    RECT saved=Bounds(leaf.hwnd);
    Check(saved.right>r.right && 4*(saved.right-saved.left)==3*(saved.bottom-saved.top),"resized at 3:4");
    POINT exposed={saved.left+12,saved.top+20},covered={saved.right-20,saved.top+20};
    RECT overlap={covered.x-8,covered.y-8,covered.x+20,covered.y+20};
    HWND normal=Box(L"BubuNormalWindow",nullptr,overlap,(HBRUSH)GetStockObject(BLACK_BRUSH));
    SetWindowPos(normal,HWND_TOP,0,0,0,0,SWP_NOSIZE|SWP_NOMOVE|SWP_NOACTIVATE);
    HWND focus=GetForegroundWindow();
    for(int i=0;i<2;i++) {
        Check(SetWindowPos(leaf.hwnd,worker,0,0,0,0,SWP_NOSIZE|SWP_NOMOVE|SWP_NOACTIVATE),"cover calendar with desktop");
        Check(IsWindowVisible(leaf.hwnd) && Hit(exposed)==worker,"old visible flag while actually covered");
        Pump(1350);
        Check(Hit(exposed)==leaf.hwnd,"desktop timer recovers pointer hit");
        Check(Hit(covered)==normal && !(GetWindowLongPtrW(leaf.hwnd,GWL_EXSTYLE)&WS_EX_TOPMOST),"normal app remains above");
        Check(focus==GetForegroundWindow(),"no change of focus");
        r=Bounds(leaf.hwnd);Check(EqualRect(&r,&saved),"recovery preserved position");
    }
    HDC dc=GetDC(leaf.hwnd),copy=CreateCompatibleDC(dc);
    Check(GetPixel(dc,12,20)==RGB(233,93,13),"exposed calendar pixel after recovery");
    HBITMAP bmp=CreateCompatibleBitmap(dc,saved.right-saved.left,saved.bottom-saved.top);
    HGDIOBJ old=SelectObject(copy,bmp);SendMessageW(leaf.hwnd,WM_PRINTCLIENT,(WPARAM)copy,PRF_CLIENT);
    Check(GetPixel(copy,12,20)==RGB(233,93,13),"calendar still paints its picture");
    SelectObject(copy,old);DeleteObject(bmp);DeleteDC(copy);ReleaseDC(leaf.hwnd,dc);
    DestroyWindow(worker);Box(L"SHELLDLL_DefView",fixtureShell,client,gray);
    Pump(1350);Check(Hit(exposed)==leaf.hwnd && Hit(covered)==normal,"replacement shell recovers the same window");
    HWND initial=leaf.hwnd;DestroyWindow(initial);
    Check(leaf.picture==picture && PresentLeaf(app,L"2026-12-08"),"recreate lost calendar");
    r=Bounds(leaf.hwnd);Check(EqualRect(&r,&saved) && Hit(exposed)==leaf.hwnd,"restore saved placement");
    HideLeaf();Pump(1400);Check(!leaf.hwnd && Hit(exposed)!=initial,"stop removes calendar");
    DestroyWindow(normal);DestroyWindow(fixtureShell);
    RegDeleteKeyW(HKEY_CURRENT_USER,settingsKey);Gdiplus::GdiplusShutdown(token);
    puts("PASS: drag, resize, real desktop cover twice, foreground app, paint, shell replacement, restore, stop.");
    return 0;
}
