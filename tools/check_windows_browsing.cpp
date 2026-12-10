// UI regression for a clean Windows test desktop during the December edition.
// Arguments: installed (or portable) program path, artwork directory, "installed" or "portable".
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <strsafe.h>
#include <stdio.h>
#include "../shared/date_navigation.h"
static HWND settings,control;
static const wchar_t *captureFolder;
static const wchar_t *navClass=L"Bubu.December.DateNavigation";
static void Check(bool ok,const char *msg){if(!ok){fprintf(stderr,"FAIL: %s (Win32 %lu)\n",msg,GetLastError());exit(1);}}
static HWND NavWindow(bool passive){
    for(HWND p=nullptr;(p=FindWindowExW(nullptr,p,navClass,nullptr));){
        if(IsWindowVisible(p) && (((GetWindowLongPtrW(p,GWL_EXSTYLE)&WS_EX_TRANSPARENT)!=0)==passive))return p;
    }
    return nullptr;
}
static HWND WaitOverlay(bool expected) {
    HWND h=nullptr;for(int i=0;i<100;++i){h=NavWindow(true);if((h!=nullptr)==expected)return h;Sleep(30);}
    Check(false,"compositor overlay changes visibility");return nullptr;
}
static bool Displays(int day) {
    control=NavWindow(false);if(!control)return false;wchar_t name[120],want[30];
    GetWindowTextW(control,name,120);wsprintfW(want,L"2026-12-%02d",day);return wcsstr(name,want)!=nullptr;
}
static void WaitDay(int day) {for(int i=0;i<400;i++){if(Displays(day))return;Sleep(50);}Check(false,"expected date on navigation surface");}
static void Switch(int id) {
    HWND target=nullptr;for(int i=0;i<200;++i){target=GetDlgItem(settings,id);if(target&&IsWindowEnabled(target))break;Sleep(50);}
    if(!target||!IsWindowEnabled(target))fprintf(stderr,"Missing or disabled control %d\n",id);
    Check(target && IsWindowEnabled(target),"settings action enabled");SendMessageW(target,BM_CLICK,0,0);
}
static void WaitApply(){for(int i=0;i<400;i++){if(IsWindowEnabled(GetDlgItem(settings,104)))return;Sleep(50);}Check(false,"background job completes");}
static void ClickBox(LeafBox box){
    int x=(int)(box.x+box.w/2),y=(int)(box.y+box.h/2);HRGN region=CreateRectRgn(0,0,0,0);
    bool active=false;for(int i=0;i<80&&!active;++i){active=GetWindowRgn(control,region)!=ERROR&&PtInRegion(region,x,y);if(!active)Sleep(25);}
    fprintf(stdout,"Click (%d,%d)\n",x,y);fflush(stdout);
    if(!active){RECT extent;GetRgnBox(region,&extent);fprintf(stderr,"Miss at (%d,%d), region (%ld,%ld)-(%ld,%ld)\n",x,y,extent.left,extent.top,extent.right,extent.bottom);}
    Check(active,"date target belongs to interactive region");DeleteObject(region);
    LPARAM p=MAKELPARAM(x,y);SendMessageW(control,WM_LBUTTONDOWN,MK_LBUTTON,p);SendMessageW(control,WM_LBUTTONUP,0,p);Sleep(75);
}
static RECT Area(HWND h){RECT r;GetWindowRect(h,&r);return r;}
static LeafBox Local(RECT r,RECT screen){return {(double)(r.left-screen.left),(double)(r.top-screen.top),(double)(r.right-r.left),(double)(r.bottom-r.top)};}
static void CheckLeaf(HWND h,const wchar_t *art,int day,bool widget){
    // A compositor can verify the actual window when cross-process PrintWindow is unavailable.
    if(captureFolder){wchar_t stem[MAX_PATH],request[MAX_PATH],result[MAX_PATH];
        swprintf(stem,MAX_PATH,L"%ls\\%ls-%02d",captureFolder,widget?L"widget":L"fixed",day);
        swprintf(request,MAX_PATH,L"%ls.ready",stem);swprintf(result,MAX_PATH,L"%ls.ok",stem);
        HANDLE file=CreateFileW(request,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);Check(file!=INVALID_HANDLE_VALUE,"new capture request");CloseHandle(file);
        for(int i=0;i<500;++i){if(GetFileAttributesW(result)!=INVALID_FILE_ATTRIBUTES)return;Sleep(50);}Check(false,"compositor screenshot matches the requested day");
    }
    using namespace Gdiplus;wchar_t path[MAX_PATH];swprintf(path,MAX_PATH,L"%ls\\desktop\\2026-12-%02d.jpg",art,day);
    Bitmap sheet(path,TRUE);Check(sheet.GetWidth()==1680,"packaged calendar artwork");Bitmap *page=sheet.Clone(0,0,780,1040,PixelFormat24bppRGB);
    RECT r;GetClientRect(h,&r);HDC device=GetDC(nullptr),dc=CreateCompatibleDC(device);HBITMAP target=CreateCompatibleBitmap(device,r.right,r.bottom);
    HGDIOBJ old=SelectObject(dc,target);SendMessageW(h,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);Bitmap expected(r.right,r.bottom,PixelFormat24bppRGB);
    {Graphics g(&expected);g.SetInterpolationMode(InterpolationModeHighQualityBicubic);g.DrawImage(page,Rect(0,0,r.right,r.bottom));}
    unsigned same=0,total=0;for(int y=7;y<r.bottom;y+=13)for(int x=8;x<r.right;x+=17){Color sc;expected.GetPixel(x,y,&sc);COLORREF got=GetPixel(dc,x,y);
        if(abs((int)sc.GetRed()-GetRValue(got))+abs((int)sc.GetGreen()-GetGValue(got))+abs((int)sc.GetBlue()-GetBValue(got))<45)++same;++total;}
    fprintf(stdout,"Printed leaf %d: %u/%u pixel samples\n",day,same,total);Check(total && same>.82*total,"rendered leaf matches the selected artwork");
    SelectObject(dc,old);DeleteObject(target);DeleteDC(dc);ReleaseDC(nullptr,device);delete page;
}
int wmain(int argc,wchar_t **argv) {
    Check(argc==4||argc==5,"program path, artwork folder and edition required, optional capture folder");if(argc==5)captureFolder=argv[4];SetProcessDPIAware();
    const wchar_t *cls=!wcscmp(argv[3],L"portable")?L"WallCalendar2027.Portable.Settings":L"WallCalendar2027.Sample.Settings";
    Check(!FindWindowW(cls,nullptr),"test requires an unused test session");SYSTEMTIME time;GetLocalTime(&time);Check(time.wYear==2026&&time.wMonth==12,"December test date");
    STARTUPINFOW si={};si.cb=sizeof(si);PROCESS_INFORMATION pi={};Check(CreateProcessW(argv[1],nullptr,nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&pi),"normal package entry point starts");
    for(int i=0;i<400&&!settings;++i){settings=FindWindowW(cls,nullptr);if(!settings)Sleep(50);}Check(settings,"settings window opened");
    Gdiplus::GdiplusStartupInput input;ULONG_PTR token;Check(Gdiplus::GdiplusStartup(&token,&input,nullptr)==Gdiplus::Ok,"start graphics");
    Switch(116);Switch(104);WaitDay(time.wDay);WaitApply();
    RECT screen=Area(control);int w=screen.right-screen.left,h=screen.bottom-screen.top;
    MONITORINFO mi={sizeof(mi)};GetMonitorInfoW(MonitorFromWindow(control,MONITOR_DEFAULTTONEAREST),&mi);
    LeafBox safe=Local(mi.rcWork,screen);PaperLayout layout=LayoutDesktopPaper(w,h);LeafBox paper=CalendarTile(&layout,0),month=CalendarTile(&layout,1);
    typedef UINT (WINAPI *Dpi)(HWND);auto get=(Dpi)GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow");HDC scaleDC=GetDC(control);
    double unit=(get?get(control):GetDeviceCaps(scaleDC,LOGPIXELSX))/96.;ReleaseDC(control,scaleDC);
    wchar_t wallpaper[MAX_PATH]={},later[MAX_PATH]={};DWORD bytes=sizeof(wallpaper);RegGetValueW(HKEY_CURRENT_USER,L"Control Panel\\Desktop",L"Wallpaper",RRF_RT_REG_SZ,nullptr,wallpaper,&bytes);
    WIN32_FILE_ATTRIBUTE_DATA before={},after={};Check(GetFileAttributesExW(wallpaper,GetFileExInfoStandard,&before),"actual wallpaper file recorded");
    int wanted=time.wDay==18?19:18;
    ClickBox(CalendarCell(month,wanted));WaitDay(wanted);CheckLeaf(WaitOverlay(true),argv[2],wanted,false);
    ClickBox(CalendarButton(paper,safe,unit,NavPrevious,0,1));WaitDay(wanted-1);
    ClickBox(CalendarButton(paper,safe,unit,NavNext,0,1));WaitDay(wanted);
    ClickBox(CalendarCell(month,31));WaitDay(31);ClickBox(CalendarButton(paper,safe,unit,NavNext,0,1));WaitDay(31);
    ClickBox(CalendarCell(month,1));WaitDay(1);ClickBox(CalendarButton(paper,safe,unit,NavPrevious,0,1));WaitDay(1);
    ClickBox(CalendarButton(paper,safe,unit,NavToday,0,1));WaitDay(time.wDay);WaitOverlay(false);
    bytes=sizeof(later);RegGetValueW(HKEY_CURRENT_USER,L"Control Panel\\Desktop",L"Wallpaper",RRF_RT_REG_SZ,nullptr,later,&bytes);
    Check(!wcscmp(later,wallpaper)&&GetFileAttributesExW(later,GetFileExInfoStandard,&after)&&!CompareFileTime(&before.ftLastWriteTime,&after.ftLastWriteTime),"browsing never rewrites the system wallpaper");
    Switch(116);Switch(118);Switch(104);HWND leaf=nullptr;for(int i=0;i<400&&!leaf;++i){leaf=FindWindowW(L"WallCalendar2027.DesktopLeaf",nullptr);if(!leaf)Sleep(50);}Check(leaf,"independent calendar opens");WaitApply();WaitDay(time.wDay);
    screen=Area(control);GetMonitorInfoW(MonitorFromWindow(leaf,MONITOR_DEFAULTTONEAREST),&mi);safe=Local(mi.rcWork,screen);
    if(get)unit=get(control)/96.;RECT leafFrame=Area(leaf);paper=Local(leafFrame,screen);
    ClickBox(CalendarButton(paper,safe,unit,NavPicker,1,0));month=CalendarPopup(paper,safe,unit);
    ClickBox(CalendarCell(month,wanted));WaitDay(wanted);CheckLeaf(leaf,argv[2],wanted,true);
    ClickBox(CalendarButton(paper,safe,unit,NavNext,1,1));WaitDay(wanted+1);RECT actual=Area(leaf);Check(EqualRect(&leafFrame,&actual),"browsing keeps independent placement");
    ClickBox(CalendarButton(paper,safe,unit,NavToday,1,1));WaitDay(time.wDay);
    Switch(105);for(int i=0;i<400&&NavWindow(false);++i)Sleep(50);Check(!NavWindow(false)&&!NavWindow(true),"stop removes all navigation windows");
    WaitApply();SendMessageW(settings,WM_COMMAND,112,0);CloseHandle(pi.hThread);CloseHandle(pi.hProcess);
    Gdiplus::GdiplusShutdown(token);puts("PASS: actual packaged app, monthly date hit targets, both round arrows, boundaries, today, independent date picker, rendered artwork and unchanged wallpaper.");return 0;
}
