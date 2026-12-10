#include "pictures.h"
#include "uninstall.h"
#include "desktop.h"
#include "leaf_widget.h"
#include <shellapi.h>
#include <commctrl.h>
#include <versionhelpers.h>
#include <wtsapi32.h>

#include "daily_updates.h"

enum Control { ContentLabel=101, Apply=104, Stop, Title, CapA, CapB, Status=110, Show, Quit, Uninstall, LoginChoice,
               CapLeaf, CheckDesktop, CheckLock, CheckCalendar };
static const int choiceIDs[]={CheckDesktop,CheckLock,CheckCalendar};
static const int captionIDs[]={CapA,CapB,CapLeaf};
static const wchar_t *dateRangeMessage=L"本版收录 2026 年 12 月 1 日至 31 日。当前电脑日期超出范围，已暂停翻页。";
static const wchar_t *className=PortableBuild?L"WallCalendar2027.Portable.Settings":L"WallCalendar2027.Sample.Settings";
static const UINT JobDone=WM_APP+1, Tray=WM_APP+2, PrepareUninstall=WM_APP+3;
static UINT taskbarCreated;
static HINSTANCE instance; static HWND window; static HFONT normalFont,titleFont;
static UINT dpi=96;
static NOTIFYICONDATAW tray={};
static HANDLE legacyProcess,stopEvent,readyEvent;
static bool busy,running,addedTray,openingAtLogin,lockNeedsConsent,loginSaveFailed;
static int activeSelection=0,refreshPending=0;
static bool desktopRestricted;
static int UnavailableChannels() {return (desktopRestricted?DesktopContent:0) | (lockNeedsConsent?LockContent:0);}
static DailyUpdates updates;
static ULONGLONG nextSystemCheck=0;
static wchar_t appliedDesktop[MAX_PATH]={};
static bool removingPortable;
static wchar_t message[340]={};
static Gdiplus::Bitmap *desktopPreview,*lockPreview,*leafPreview;
static HMONITOR previewMonitor;
enum { SettingsWidth=454, SettingsHeight=386 };
static int scrollX,scrollY,previewTrim;
static bool arranging;
static int previewAspect=-1;
static wchar_t previewDay[11]={};
#include "date_navigation.h"
static HWND Ctrl(int id) {return GetDlgItem(window,id);}
static int Px(int n) {return MulDiv(n,(int)dpi,96);}
static void Say(const wchar_t *s) {SetWindowTextW(Ctrl(Status),s);}
static int Selected() {
    int selection=0;
    for(int i=0;i<3;i++) if(IsDlgButtonChecked(window,choiceIDs[i])==BST_CHECKED) selection|=1<<i;
    return NormalizeDisplaySelection(selection);
}
static DWORD Pref(const wchar_t *name,DWORD fallback) {
    if(PortableBuild && !lstrcmpW(name,L"Selection")) {
        wchar_t profile[MAX_PATH];
        return PortableProfile(profile)?GetPrivateProfileIntW(L"Calendar",name,(int)fallback,profile):fallback;
    }
    DWORD val=0,size=sizeof(val);
    return RegGetValueW(HKEY_CURRENT_USER,settingsKey,name,RRF_RT_REG_DWORD,nullptr,&val,&size)==ERROR_SUCCESS?val:fallback;
}
static void SetPref(const wchar_t *name,int data) {
    if(PortableBuild && !lstrcmpW(name,L"Selection")) {
        wchar_t profile[MAX_PATH],value[16];
        wsprintfW(value,L"%d",data);
        if(PortableProfile(profile)) WritePrivateProfileStringW(L"Calendar",name,value,profile);
        return;
    }
    DWORD val=(DWORD)data; RegSetKeyValueW(HKEY_CURRENT_USER,settingsKey,name,REG_DWORD,&val,sizeof(val));
}
static Gdiplus::Rect PreviewBox(int selection,int index) {
    int visible=selection?selection:AllContent;
    int count=0,slot=0;
    for(int i=0;i<3;i++) if(visible & (1<<i)) {
        if(i<index) ++slot;
        ++count;
    }
    int left=22+slot*421/count;
    int right=22+(slot+1)*421/count-11;
    return Gdiplus::Rect(Px(left)-scrollX,Px(56)-scrollY,Px(right)-Px(left),Px(112)-previewTrim);
}
static void DrawPreviews(HDC dc) {
    using namespace Gdiplus;
    wchar_t day[11];bool available=TodayKey(day);
    int selection=Selected(),visible=selection?selection:AllContent;
    previewMonitor=MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST);
    MONITORINFO screen={sizeof(screen)};
    if(!GetMonitorInfoW(previewMonitor,&screen)) screen.rcMonitor={0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN)};
    int lockWidth=GetSystemMetrics(SM_CXSCREEN),lockHeight=GetSystemMetrics(SM_CYSCREEN);
    int aspect=LockAspect(lockWidth,lockHeight);
    if(lstrcmpW(day,previewDay)!=0) {
        delete desktopPreview;desktopPreview=nullptr;delete lockPreview;lockPreview=nullptr;
        delete leafPreview;leafPreview=nullptr;
        StringCchCopyW(previewDay,11,day);
    }
    if(!available) return;
    if((visible & DesktopContent) && !desktopPreview) desktopPreview=DesktopPicture(day);
    if((visible & LockContent) && (!lockPreview || aspect!=previewAspect)) {
        delete lockPreview;lockPreview=LockPicture(day,aspect);previewAspect=aspect;
    }
    if((visible & CalendarContent) && !leafPreview) leafPreview=LeafPicture(day);
    Bitmap *pictures[]={desktopPreview,lockPreview,leafPreview};
    Graphics g(dc);g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    for(int i=0;i<3;i++) {
        Bitmap *image=pictures[i];
        if(!(visible & (1<<i)) || !image) continue;
        Rect box=PreviewBox(selection,i);
        Rect fit=i==0?Fit(box,screen.rcMonitor.right-screen.rcMonitor.left,screen.rcMonitor.bottom-screen.rcMonitor.top):
                      Fit(box,image->GetWidth(),image->GetHeight());
        if(i==0) DrawDesktopPaper(g,*image,fit);
        else if(i==1) {fit=Fit(box,lockWidth,lockHeight);DrawLockScene(g,fit,*image,LockScene(day),aspect);}
        else g.DrawImage(image,fit);
        if(!selection) {SolidBrush muted(Color(115,249,249,247));g.FillRectangle(&muted,fit);}
    }
}
static void MakeControl(int id,const wchar_t *kind,const wchar_t *text,DWORD style,int x,int y,int w,int h) {
    CreateWindowExW(0,kind,text,WS_CHILD|WS_VISIBLE|style,Px(x),Px(y),Px(w),Px(h),window,
                    (HMENU)(INT_PTR)id,instance,nullptr);
}
static void ResizeControl(int id,int x,int y,int w,int h) {
    MoveWindow(Ctrl(id),Px(x)-scrollX,Px(y)-scrollY-(y>=200?previewTrim:0),Px(w),Px(h),TRUE);
}
static void LayoutCaptions() {
    int selection=Selected();
    for(int i=0;i<3;i++) {
        HWND caption=Ctrl(captionIDs[i]);
        bool visible=!selection || (selection & (1<<i));
        if(visible) {
            auto box=PreviewBox(selection,i);
            MoveWindow(caption,box.X,Px(174)-previewTrim-scrollY,box.Width,Px(22),TRUE);
        }
        ShowWindow(caption,visible?SW_SHOWNA:SW_HIDE);
    }
}
static void SetFonts() {
    HFONT old=normalFont,oldTitle=titleFont;
    normalFont=CreateFontW(-Px(14),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
    titleFont=CreateFontW(-Px(23),0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
    for(int i=ContentLabel;i<=CheckCalendar;i++) if(Ctrl(i)) SendMessageW(Ctrl(i),WM_SETFONT,(WPARAM)(i==Title?titleFont:normalFont),TRUE);
    if(old) DeleteObject(old);if(oldTitle) DeleteObject(oldTitle);
}
static void Layout() {
    ResizeControl(Title,22,16,410,34);
    LayoutCaptions();
    ResizeControl(ContentLabel,22,211,78,24);
    ResizeControl(CheckDesktop,106,208,74,24);ResizeControl(CheckLock,192,208,74,24);ResizeControl(CheckCalendar,278,208,145,24);
    ResizeControl(LoginChoice,23,247,260,24); ResizeControl(Status,22,278,410,46);
    ResizeControl(Apply,22,333,110,32);ResizeControl(Stop,144,333,110,32);
    ResizeControl(Uninstall,326,333,106,32);
}

static int LimitInt(int n,int low,int high) {return n<low?low:(n>high?high:n);}
static void FitSettingsContent() {
    if(arranging || !Ctrl(Apply) || IsIconic(window)) return;
    arranging=true;
    // Keep the chosen text size. Give up preview height first, then enable native scrolling.
    ShowScrollBar(window,SB_BOTH,FALSE);
    int fullW=Px(SettingsWidth),fullH=Px(SettingsHeight),maxTrim=Px(94);
    RECT box={};
    for(int pass=0;pass<2;pass++) {
        GetClientRect(window,&box);
        if(box.right<fullW) ShowScrollBar(window,SB_HORZ,TRUE);
        if(box.bottom<fullH-maxTrim) ShowScrollBar(window,SB_VERT,TRUE);
    }
    GetClientRect(window,&box);
    previewTrim=LimitInt(fullH-box.bottom,0,maxTrim);
    SCROLLINFO si={sizeof(si),SIF_RANGE|SIF_PAGE|SIF_POS,0,fullW-1,(UINT)box.right,scrollX};
    scrollX=SetScrollInfo(window,SB_HORZ,&si,TRUE);
    si.nMax=fullH-previewTrim-1;si.nPage=(UINT)box.bottom;si.nPos=scrollY;
    scrollY=SetScrollInfo(window,SB_VERT,&si,TRUE);
    Layout();InvalidateRect(window,nullptr,TRUE);arranging=false;
}
static void ScrollSettings(int bar,int action,int lines=1) {
    SCROLLINFO s={sizeof(s),SIF_ALL};
    if(!GetScrollInfo(window,bar,&s)) return;
    int pos=s.nPos;
    switch(action) {
    case SB_LINEUP: pos-=Px(20)*lines;break;
    case SB_LINEDOWN: pos+=Px(20)*lines;break;
    case SB_PAGEUP: pos-=(int)s.nPage;break;
    case SB_PAGEDOWN: pos+=(int)s.nPage;break;
    case SB_TOP: pos=0;break;
    case SB_BOTTOM: pos=s.nMax;break;
    case SB_THUMBTRACK:case SB_THUMBPOSITION: pos=s.nTrackPos;break;
    default:return;
    }
    s.fMask=SIF_POS;s.nPos=pos;
    int &offset=bar==SB_HORZ?scrollX:scrollY;
    int next=SetScrollInfo(window,bar,&s,TRUE);
    if(offset!=next) {offset=next;Layout();InvalidateRect(window,nullptr,TRUE);}
}
static RECT SettingsFrame(RECT work,POINT origin,bool center,DWORD style) {
    RECT r={0,0,Px(SettingsWidth),Px(SettingsHeight)};
    typedef BOOL (WINAPI *AdjustForDpi)(LPRECT,DWORD,BOOL,DWORD,UINT);
    auto adjust=(AdjustForDpi)GetProcAddress(GetModuleHandleW(L"user32.dll"),"AdjustWindowRectExForDpi");
    style&=~(WS_VSCROLL|WS_HSCROLL);
    if(!adjust || !adjust(&r,style,FALSE,WS_EX_CONTROLPARENT,dpi))
        AdjustWindowRectEx(&r,style,FALSE,WS_EX_CONTROLPARENT);
    int w=LimitInt(r.right-r.left,1,work.right-work.left),h=LimitInt(r.bottom-r.top,1,work.bottom-work.top);
    int x=center?(work.right+work.left-w)/2:LimitInt(origin.x,work.left,work.right-w);
    int y=center?(work.bottom+work.top-h)/2:LimitInt(origin.y,work.top,work.bottom-h);
    return {x,y,x+w,y+h};
}
static void FitSettingsWindow(HWND h,const RECT *suggested=nullptr) {
    if(IsIconic(h)) return;
    RECT current; if(!GetWindowRect(h,&current)) return;
    RECT location=suggested?*suggested:current;
    MONITORINFO info={sizeof(info)};
    if(!GetMonitorInfoW(MonitorFromRect(&location,MONITOR_DEFAULTTONEAREST),&info) || IsRectEmpty(&info.rcWork)) return;
    RECT target=SettingsFrame(info.rcWork,{location.left,location.top},false,(DWORD)GetWindowLongPtrW(h,GWL_STYLE));
    if(!EqualRect(&target,&current))
        SetWindowPos(h,nullptr,target.left,target.top,target.right-target.left,target.bottom-target.top,SWP_NOZORDER|SWP_NOACTIVATE);
    FitSettingsContent();
}
static void UpdateChoices(bool hint) {
    int selection=Selected();
    wchar_t day[11];bool available=TodayKey(day);
    LayoutCaptions();
    if(selection & DesktopContent) CheckDlgButton(window,CheckCalendar,BST_UNCHECKED);
    for(int id:choiceIDs) EnableWindow(Ctrl(id),!busy && (id!=CheckCalendar || !(selection & DesktopContent)));
    EnableWindow(Ctrl(Apply),!busy && (!selection || available));
    EnableWindow(Ctrl(Stop),!busy);
    EnableWindow(Ctrl(LoginChoice),!busy && selection && available);
    if(hint) {
        if(!available) Say(dateRangeMessage);
        else if(!selection) Say(running?L"点「应用选择」会停止使用。":L"勾选想用的内容，再点「应用选择」。");
        else if(selection & DesktopContent) Say(L"点月历选日期，或点历页两侧的圆箭头翻一天。");
        else if(selection & CalendarContent) Say(L"点圆箭头翻页，点「选日期」看月历。拖动历页换位置，拖四角可缩放。");
        else Say(L"勾选的内容会跟随电脑日期，每天自动更新。");
    }
    InvalidateRect(window,nullptr,TRUE);
}
static void InitControls() {
    MakeControl(Title,L"STATIC",L"壁纸与桌面万年历",0,0,0,0,0);
    MakeControl(CapA,L"STATIC",L"桌面 · 薄荷便笺",SS_CENTER,0,0,0,0);
    MakeControl(CapB,L"STATIC",L"锁屏 · 每日轮换",SS_CENTER,0,0,0,0);
    MakeControl(CapLeaf,L"STATIC",L"独立万年历",SS_CENTER,0,0,0,0);
    MakeControl(ContentLabel,L"STATIC",L"显示内容",0,0,0,0,0);
    const wchar_t *names[]={L"桌面",L"锁屏",L"独立万年历"};
    for(int i=0;i<3;i++) MakeControl(choiceIDs[i],L"BUTTON",names[i],BS_AUTOCHECKBOX|WS_TABSTOP,0,0,0,0);
    MakeControl(Status,L"STATIC",L"",SS_LEFT,0,0,0,0);
    MakeControl(Apply,L"BUTTON",L"应用选择",BS_DEFPUSHBUTTON|WS_TABSTOP,0,0,0,0);
    MakeControl(Stop,L"BUTTON",L"停止使用",BS_PUSHBUTTON|WS_TABSTOP,0,0,0,0);
    MakeControl(Uninstall,L"BUTTON",PortableBuild?L"移除便携版":L"一键卸载",BS_PUSHBUTTON|WS_TABSTOP,0,0,0,0);
    MakeControl(LoginChoice,L"BUTTON",L"开机后自动打开万年历",BS_AUTOCHECKBOX|WS_TABSTOP,0,0,0,0);
    DWORD selection=Pref(L"Selection",MAXDWORD);
    if(selection==MAXDWORD) selection=PortableBuild?0:SelectionFromLegacyMode((int)Pref(L"Mode",MAXDWORD));
    selection=NormalizeDisplaySelection(selection);
    if(!PortableBuild) {
        SetPref(L"Selection",selection);
        RegDeleteKeyValueW(HKEY_CURRENT_USER,settingsKey,L"DesktopCalendarDefaultSet");
        RegDeleteKeyValueW(HKEY_CURRENT_USER,settingsKey,L"Mode");
        RegDeleteKeyValueW(HKEY_CURRENT_USER,settingsKey,L"CalendarDate");
    }
    for(int i=0;i<3;i++) CheckDlgButton(window,choiceIDs[i],(selection & (1<<i))?BST_CHECKED:BST_UNCHECKED);
    CheckDlgButton(window,LoginChoice,Pref(L"LoginChoice",0)?BST_CHECKED:BST_UNCHECKED);
    SetFonts();FitSettingsContent();UpdateChoices(true);
}
static HANDLE StartHelper(const wchar_t *exe,const wchar_t *args,bool elevate) {
    wchar_t program[MAX_PATH];
    if(!AppFile(program,exe)) return nullptr;
    SHELLEXECUTEINFOW info={sizeof(info)};info.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_NOASYNC;
    info.hwnd=window;info.lpFile=program;info.lpParameters=args;info.lpVerb=elevate?L"runas":L"open";info.nShow=SW_HIDE;
    return ShellExecuteExW(&info)?info.hProcess:nullptr;
}
static bool EndLegacy() {
    if(!legacyProcess) return true;
    SetEvent(stopEvent);
    if(WaitForSingleObject(legacyProcess,10000)!=WAIT_OBJECT_0) return false;
    DWORD code=0;GetExitCodeProcess(legacyProcess,&code);CloseHandle(legacyProcess);legacyProcess=nullptr;
    return code==0;
}
static DWORD StartLegacy() {
    if(!EndLegacy()) return ERROR_BUSY;
    wchar_t args[32]; wsprintfW(args,L"%u",GetCurrentProcessId());
    ResetEvent(readyEvent); ResetEvent(stopEvent);
    HANDLE child=StartHelper(L"LegacyLock.exe",args,true);
    if(!child) return GetLastError();
    HANDLE waits[]={child,readyEvent};
    DWORD waited=WaitForMultipleObjects(2,waits,FALSE,20000);
    if(waited==WAIT_OBJECT_0+1) {legacyProcess=child;return 0;}
    if(waited==WAIT_TIMEOUT) {legacyProcess=child;return ERROR_RETRY;}
    DWORD error=ERROR_GEN_FAILURE;
    if(waited==WAIT_OBJECT_0) GetExitCodeProcess(child,&error);
    SetEvent(stopEvent);CloseHandle(child);
    return error?error:ERROR_GEN_FAILURE;
}
static DWORD ModernLock(const wchar_t *day,bool verify) {
    wchar_t cache[MAX_PATH],frame[MAX_PATH],temp[MAX_PATH],name[85],args[MAX_PATH+40];
    wsprintfW(name,L"scene5-lock-%s-%dx%d.jpg",day,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN));
    if(!CacheFolder(cache) || !JoinPath(frame,cache,name)) return ERROR_WRITE_FAULT;
    if(!verify || !PathFileExistsW(frame)) {
        verify=false;
        if(!GetTempFileNameW(cache,L"wcl",0,temp)) return ERROR_WRITE_FAULT;
        if(!LockJPEG(day,temp,false) || !MoveFileExW(temp,frame,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
            DeleteFileW(temp); return ERROR_WRITE_FAULT;
        }
    }
    if(FAILED(StringCchPrintfW(args,ARRAYSIZE(args),L"%s \"%s\" %s",verify?L"--verify":L"--apply",frame,
                              PortableBuild?L"portable":L"installed"))) return ERROR_BUFFER_OVERFLOW;
    HANDLE task=StartHelper(L"ModernLock.exe",args,false);
    if(!task) return GetLastError();
    DWORD code=ERROR_TIMEOUT;
    if(WaitForSingleObject(task,35000)==WAIT_OBJECT_0) GetExitCodeProcess(task,&code);
    CloseHandle(task);
    if(code==0 && !verify) RegSetKeyValueW(HKEY_CURRENT_USER,settingsKey,L"LastLockFrame",REG_SZ,name,(lstrlenW(name)+1)*sizeof(wchar_t));
    return code;
}
static void OpenUninstaller() {
    if(UninstallInProgress()) {Say(L"卸载程序已打开。");return;}
    wchar_t installed[MAX_PATH]={},registered[MAX_PATH],program[MAX_PATH];
    DWORD cb=sizeof(installed);
    if(RegGetValueW(HKEY_LOCAL_MACHINE,installKey,L"InstallLocation",RRF_RT_REG_SZ,nullptr,installed,&cb)!=ERROR_SUCCESS ||
       !JoinPath(registered,installed,L"Uninstall.exe") || !AppFile(program,L"Uninstall.exe") ||
       lstrcmpiW(registered,program)!=0 || !PathFileExistsW(program)) {
        Say(L"找不到这个副本的卸载程序。请从开始菜单打开已安装的版本。");return;
    }
    SHELLEXECUTEINFOW launch={sizeof(launch)};
    launch.fMask=SEE_MASK_NOASYNC;launch.hwnd=window;launch.lpVerb=L"open";launch.lpFile=program;launch.nShow=SW_SHOWNORMAL;
    if(!ShellExecuteExW(&launch))
        Say(GetLastError()==ERROR_CANCELLED?L"已取消卸载。":L"系统未能打开卸载程序。");
}
struct Job {
    int selection,attempt,succeeded;
    bool stop,verifyLock;
    DWORD lockError;
    wchar_t day[11];
    Gdiplus::Bitmap *page;
};
static Job job={};
static DWORD WINAPI Work(void *) {
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    bool ok=true;
    if(job.stop) {
        ok=EndLegacy();
        if(!RestorePersonalDesktop(false)) ok=false;
        StringCchCopyW(message,340,ok?L"已停止使用。":L"已停止自动更新。请检查系统壁纸是否已还原。");
    } else {
        if(job.attempt & DesktopContent) {
            bool set=(job.selection & DesktopContent) ? SetDesktop(job.day,appliedDesktop) :
                RestorePersonalDesktop((job.selection & CalendarContent)!=0);
            if(set) job.succeeded|=DesktopContent;
        }
        if(job.attempt & CalendarContent) job.page=LeafPicture(job.day);
        if(job.attempt & LockContent) {
            if(!(job.selection & LockContent)) job.lockError=EndLegacy()?0:ERROR_BUSY;
            else if(IsWindows8OrGreater()) job.lockError=ModernLock(job.day,job.verifyLock);
            else {
                if(!legacyProcess) job.lockError=StartLegacy();
                if(!job.lockError) {
                    wchar_t applied[11]={};DWORD size=sizeof(applied);
                    if(RegGetValueW(HKEY_LOCAL_MACHINE,LegacyBackupKey,L"AppliedDay",RRF_RT_REG_SZ,nullptr,applied,&size)!=ERROR_SUCCESS ||
                       lstrcmpW(job.day,applied)) job.lockError=ERROR_RETRY;
                }
            }
            if(!job.lockError) job.succeeded|=LockContent;
        }
    }
    CoUninitialize();PostMessageW(window,JobDone,ok,0);return 0;
}
static void Begin(bool stop,bool automatic=false,bool verifyLock=false) {
    if(busy) return;
    job={};
    job.selection=automatic?activeSelection:Selected();
    job.stop=stop || !job.selection;
    if(job.stop) CloseDateNavigation();
    if(!job.stop && !TodayKey(job.day)) {Say(dateRangeMessage);return;}
    if(!job.stop && !automatic && (job.selection & LockContent) && !legacyProcess && !IsWindows8OrGreater() &&
       MessageBoxW(window,L"Windows 7 的锁屏图会影响这台电脑的所有用户。系统会请求管理员确认，点「停止使用」会恢复原设置。继续吗？",
                   L"启用 Windows 7 锁屏",MB_OKCANCEL|MB_ICONINFORMATION)!=IDOK) return;
    if(!job.stop) {
        if(!automatic) {
            activeSelection=job.selection;running=true;lockNeedsConsent=false;
            updates.invalidate(AllContent);
            SetPref(L"Selection",activeSelection);SetPref(L"LeafShown",(activeSelection & CalendarContent)!=0);
            bool login=IsDlgButtonChecked(window,LoginChoice)==BST_CHECKED;
            loginSaveFailed=!SetDailyLogin(login);
            SetPref(L"LoginChoice",login);SetPref(L"ResumeDaily",login && !loginSaveFailed);
        }
        updates.enterDay((job.day[8]-L'0')*10+job.day[9]-L'0',activeSelection);
        job.attempt=updates.pending(activeSelection,UnavailableChannels(),GetTickCount64());
        if(!job.attempt) return;
        job.verifyLock=verifyLock;
        if(!nextSystemCheck) nextSystemCheck=GetTickCount64()+300000;
    }
    busy=true;UpdateChoices(false);
    if(!automatic) Say(L"正在处理，请稍候…");
    HANDLE t=CreateThread(nullptr,0,Work,nullptr,0,nullptr);
    if(t) CloseHandle(t);
    else {StringCchCopyW(message,340,L"暂时无法启动换图任务。");PostMessageW(window,JobDone,0,0);}
}
static void Tick(int refresh=0) {
    wchar_t day[11];bool available=TodayKey(day);
    refreshPending |= refresh & activeSelection;
    if(IsWindowVisible(window) && lstrcmpW(day,previewDay)) UpdateChoices(!running && !busy);
    if(busy || !running) return;
    if(!available) {
        CloseDateNavigation();
        if(updates.day) {
            HideLeaf();EndLegacy();RestorePersonalDesktop(false);
            updates={};appliedDesktop[0]=0;refreshPending=0;
        }
        Say(dateRangeMessage);return;
    }
    int today=(day[8]-L'0')*10+day[9]-L'0';
    updates.enterDay(today,activeSelection);
    SyncDateNavigation();
    if(legacyProcess && WaitForSingleObject(legacyProcess,0)==WAIT_OBJECT_0) {
        EndLegacy();lockNeedsConsent=true;
        Say(L"Windows 7 锁屏需要再次授权。点「应用选择」可重试，其他内容会继续更新。");
    }
    if(refreshPending) {updates.invalidate(refreshPending);refreshPending=0;}
    ULONGLONG now=GetTickCount64();
    bool verify=false;
    if(now>=nextSystemCheck) {
        nextSystemCheck=now+300000;
        if((activeSelection & DesktopContent) && (updates.completed & DesktopContent) && appliedDesktop[0]) {
            PersonalDesktop actual={};
            if(!PathFileExistsW(appliedDesktop) || (ReadDesktop(actual) && lstrcmpiW(actual.path,appliedDesktop) && !IsThemeCache(actual.path)))
                updates.invalidate(DesktopContent);
        }
        if((activeSelection & LockContent) && (updates.completed & LockContent) && IsWindows8OrGreater()) {
            updates.invalidate(LockContent);verify=true;
        }
    }
    if((activeSelection & CalendarContent) && (updates.completed & CalendarContent) && !IsWindow(leaf.hwnd))
        updates.invalidate(CalendarContent);
    if(updates.pending(activeSelection,UnavailableChannels(),now)) Begin(false,true,verify);
}
static LRESULT CALLBACK WindowProc(HWND h,UINT m,WPARAM w,LPARAM l) {
    if(taskbarCreated && m==taskbarCreated && tray.cbSize) {
        addedTray=Shell_NotifyIconW(NIM_ADD,&tray);
        if(IsWindow(leaf.hwnd) && !leaf.dragging) KeepLeafOnDesktop(leaf.hwnd);
        return 0;
    }
    switch(m) {
    case BrowseDateMessage:ChooseBrowseDate((int)w,(int)l);return 0;
    case LeafPositionChanged: {
        MSG pending;while(PeekMessageW(&pending,h,LeafPositionChanged,LeafPositionChanged,PM_REMOVE)){}
        if(!busy)SyncDateNavigation();return 0;}
    case WM_CREATE:
        window=h;InitControls();SetTimer(h,1,15000,nullptr);
        WTSRegisterSessionNotification(h,NOTIFY_FOR_THIS_SESSION);return 0;
    case WM_PAINT: {PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);DrawPreviews(dc);EndPaint(h,&ps);return 0;}
    case WM_SIZE:if(w!=SIZE_MINIMIZED) FitSettingsContent();return 0;
    case WM_HSCROLL:case WM_VSCROLL:ScrollSettings(m==WM_HSCROLL?SB_HORZ:SB_VERT,LOWORD(w));return 0;
    case WM_MOUSEWHEEL: {
        int delta=GET_WHEEL_DELTA_WPARAM(w);
        ScrollSettings((GET_KEYSTATE_WPARAM(w)&MK_SHIFT)?SB_HORZ:SB_VERT,delta>0?SB_LINEUP:SB_LINEDOWN,3);return 0;}
    case WM_EXITSIZEMOVE:FitSettingsWindow(h);return 0;
    case WM_COMMAND: {
        int id=LOWORD(w);
        if(id==Apply) Begin(false);else if(id==Stop) Begin(true);
        else if(id==Show) {ShowWindow(h,SW_RESTORE);UpdateChoices(!running && !busy);SetForegroundWindow(h);}
        else if(id==Quit && !busy) DestroyWindow(h);
        else if(id==Uninstall && !busy) {
            if(!PortableBuild) OpenUninstaller();
            else if(MessageBoxW(window,L"将停止使用、清理便携版设置并退出。之后可以直接删除解压的文件夹。",L"移除便携版",MB_OKCANCEL|MB_ICONQUESTION)==IDOK) {
                removingPortable=true;Begin(true);
            }
        }
        else if(id>=CheckDesktop && id<=CheckCalendar && HIWORD(w)==BN_CLICKED) UpdateChoices(true);
        return 0;
    }
    case JobDone:
        if(!job.stop && job.page && ShowLeaf(instance,job.page,job.day)) {
            job.page=nullptr; job.succeeded|=CalendarContent;
        }
        delete job.page;job.page=nullptr;
        busy=false;
        if(job.stop) {
            CloseDateNavigation();HideLeaf();running=false;lockNeedsConsent=false;refreshPending=activeSelection=0;
            updates={};appliedDesktop[0]=0;
            for(int id:choiceIDs) CheckDlgButton(window,id,BST_UNCHECKED);
            CheckDlgButton(window,LoginChoice,BST_UNCHECKED);
            SetPref(L"Selection",0);SetPref(L"LeafShown",0);SetPref(L"LoginChoice",0);SetPref(L"ResumeDaily",0);SetDailyLogin(false);
            if(removingPortable) {
                removingPortable=false;
                if(w) {
                    wchar_t profile[MAX_PATH];
                    if(PortableProfile(profile)) WritePrivateProfileStringW(L"Calendar",nullptr,nullptr,profile);
                    CleanUserSampleData();DestroyWindow(h);return 0;
                }
            }
        } else {
            if(!(activeSelection & CalendarContent)) HideLeaf();
            if(!IsWindows8OrGreater() && job.lockError && !legacyProcess && (activeSelection & LockContent))
                lockNeedsConsent=true; // Raising another UAC prompt requires a user action.
            updates.finish(job.attempt,job.succeeded,GetTickCount64());
            if(lockNeedsConsent) StringCchCopyW(message,340,L"Windows 7 锁屏需要管理员确认。点「应用选择」可重试，其他内容会继续更新。");
            else if(job.succeeded!=job.attempt) {
                int pending=job.attempt & ~job.succeeded;
                const wchar_t *part=pending==LockContent?L"锁屏":pending==DesktopContent?L"桌面":pending==CalendarContent?L"万年历":L"部分内容";
                wsprintfW(message,L"%s尚未更新，将自动重试。",part);
            } else if(desktopRestricted && (activeSelection & DesktopContent))
                StringCchCopyW(message,340,L"此 Windows 7 版本限制更换桌面。其他勾选的内容会继续更新。");
            else if(loginSaveFailed) StringCchCopyW(message,340,L"今日内容已更新。开机自动打开的设置未保存，请重新应用选择。");
            else wsprintfW(message,L"已按 %s 更新勾选的内容。",job.day);
        }
        UpdateChoices(false);
        if(openingAtLogin && (!w || job.succeeded!=job.attempt)) ShowWindow(h,SW_SHOWNORMAL);
        openingAtLogin=false;
        Say(message);
        if(running) Tick();
        return 0;
    // The uninstaller sends this only after its own confirmation. WM_CLOSE
    // normally hides a running calendar in the tray, so it cannot be used here.
    case PrepareUninstall:
        if(!UninstallInProgress()) return 0;
        if(busy) return 2;
        running=false;
        if(!EndLegacy() && legacyProcess) return 3;
        CloseDateNavigation();HideLeaf();CleanUserSampleData();
        DestroyWindow(h);
        return 1;
    case WM_TIMER:case WM_TIMECHANGE: Tick();return 0;
    case WM_WTSSESSION_CHANGE:
        if(w==WTS_SESSION_LOCK || w==WTS_SESSION_UNLOCK || w==WTS_CONSOLE_CONNECT || w==WTS_REMOTE_CONNECT) Tick(LockContent);
        return 0;
    case WM_POWERBROADCAST: if(w==PBT_APMRESUMEAUTOMATIC) Tick(LockContent);return TRUE;
    case WM_DISPLAYCHANGE:
        FitSettingsWindow(h);
        if(IsWindow(leaf.hwnd)) {
            FinishLeafDrag(leaf.hwnd,false);
            SendMessageW(leaf.hwnd,RestoreLeafPosition,0,0);
        }
        Tick(DesktopContent|LockContent);return 0;
    case WM_MOVE:
        if(previewMonitor!=MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST)) InvalidateRect(h,nullptr,TRUE);
        break;
    case WM_SETTINGCHANGE:
        if(w==SPI_SETWORKAREA) {FitSettingsWindow(h);if(IsWindow(leaf.hwnd)) SendMessageW(leaf.hwnd,RestoreLeafPosition,0,0);}
        return 0;
    case WM_DPICHANGED:dpi=HIWORD(w);SetFonts();FitSettingsWindow(h,(RECT *)l);return 0;
    case Tray:
        if(l==WM_LBUTTONUP || l==WM_LBUTTONDBLCLK) SendMessageW(h,WM_COMMAND,Show,0);
        else if(l==WM_RBUTTONUP) {HMENU menu=CreatePopupMenu();AppendMenuW(menu,MF_STRING,Show,L"壁纸设置");
            AppendMenuW(menu,MF_STRING,Stop,L"停止使用");AppendMenuW(menu,MF_STRING,Quit,L"退出");
            POINT p;GetCursorPos(&p);SetForegroundWindow(h);
            TrackPopupMenu(menu,TPM_RIGHTBUTTON,p.x,p.y,0,h,nullptr);DestroyMenu(menu);}
        return 0;
    case WM_CLOSE:
        if(busy) return 0;
        if(running && addedTray) ShowWindow(h,SW_HIDE);else DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        CloseDateNavigation();
        WTSUnRegisterSessionNotification(h);
        if(addedTray) Shell_NotifyIconW(NIM_DELETE,&tray);
        HideLeaf();
        EndLegacy();PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(h,m,w,l);
}
extern "C" void appEntry() {
    instance=GetModuleHandleW(nullptr);
    if(UninstallInProgress()) {
        int count=0;
        wchar_t **args=CommandLineToArgvW(GetCommandLineW(),&count);
        if(args && count==2 && lstrcmpW(args[1],L"--clean-profile")==0) CleanUserSampleData();
        if(args) LocalFree(args);
        ExitProcess(0);
    }
    int argc=0;wchar_t **args=CommandLineToArgvW(GetCommandLineW(),&argc);
    openingAtLogin=args && argc==2 && !lstrcmpW(args[1],L"--daily-login");
    if(args) LocalFree(args);
    if(openingAtLogin && !Pref(L"ResumeDaily",0)) ExitProcess(0);
    HANDLE mutex=CreateMutexW(nullptr,FALSE,L"Local\\WallCalendar2027.Sample.Window");
    if(!mutex || GetLastError()==ERROR_ALREADY_EXISTS) {
        HWND old=FindWindowW(className,nullptr);
        if(old && !openingAtLogin) PostMessageW(old,WM_COMMAND,Show,0);
        else if(!openingAtLogin && FindWindowW(PortableBuild?L"WallCalendar2027.Sample.Settings":L"WallCalendar2027.Portable.Settings",nullptr))
            MessageBoxW(nullptr,L"另一个版本的万年历正在运行。请先从系统托盘退出它，再打开这个版本。",BUBU_APP_NAME,MB_OK|MB_ICONINFORMATION);
        ExitProcess(0);
    }
    Gdiplus::GdiplusStartupInput input;ULONG_PTR token=0;
    if(Gdiplus::GdiplusStartup(&token,&input,nullptr)!=Gdiplus::Ok) ExitProcess(2);
    HDC dc=GetDC(nullptr);dpi=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(nullptr,dc);
    HRESULT uiCom=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    InitCommonControls();taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW wc={};wc.hInstance=instance;wc.lpfnWndProc=WindowProc;wc.lpszClassName=className;
    wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));RegisterClassW(&wc);
    DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
    RECT desk={0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN)};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&desk,0);
    RECT r=SettingsFrame(desk,{},true,style);
    window=CreateWindowExW(WS_EX_CONTROLPARENT,className,PortableBuild?BUBU_APP_NAME L" · 便携版":BUBU_APP_NAME,style,
        r.left,r.top,r.right-r.left,r.bottom-r.top,nullptr,nullptr,instance,nullptr);
    if(!window) ExitProcess(3);
    wchar_t event[80];wsprintfW(event,L"Local\\WallCalendar2027.Stop.%u",GetCurrentProcessId());
    stopEvent=CreateEventW(nullptr,TRUE,FALSE,event);
    wsprintfW(event,L"Local\\WallCalendar2027.Ready.%u",GetCurrentProcessId());readyEvent=CreateEventW(nullptr,TRUE,FALSE,event);
    tray.cbSize=sizeof(tray);tray.hWnd=window;tray.uID=1;tray.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;
    tray.uCallbackMessage=Tray;tray.hIcon=wc.hIcon;StringCchCopyW(tray.szTip,128,BUBU_APP_NAME);addedTray=Shell_NotifyIconW(NIM_ADD,&tray);
    if(!openingAtLogin || !addedTray) {ShowWindow(window,SW_SHOWNORMAL);UpdateWindow(window);}
    DWORD edition=0;
    if(!IsWindows8OrGreater() && GetProductInfo(6,1,0,0,&edition))
        desktopRestricted=edition==PRODUCT_STARTER || edition==PRODUCT_STARTER_N;
    activeSelection=Selected();
    running=activeSelection!=0;
    if(running) {
        if(!openingAtLogin && Pref(L"LoginChoice",0)) {
            loginSaveFailed=!SetDailyLogin(true);
            SetPref(L"ResumeDaily",!loginSaveFailed);
        }
        Tick();
    }
    MSG msg;while(GetMessageW(&msg,nullptr,0,0)>0) {if(!IsDialogMessageW(window,&msg)) {TranslateMessage(&msg);DispatchMessageW(&msg);}}
    CloseHandle(stopEvent);CloseHandle(readyEvent);CloseHandle(mutex);DeleteObject(normalFont);DeleteObject(titleFont);
    delete desktopPreview;delete lockPreview;delete leafPreview;
    Gdiplus::GdiplusShutdown(token);if(SUCCEEDED(uiCom)) CoUninitialize();ExitProcess(0);
}
