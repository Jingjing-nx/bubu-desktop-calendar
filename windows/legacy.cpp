// Win7 uses the machine's OEM logon picture. This helper only lives for the
// interactive session and uses the local clock for each day's picture.
#include "pictures.h"
#include <shellapi.h>
#include <versionhelpers.h>

static const wchar_t *oemKey=L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Authentication\\LogonUI\\Background";
static wchar_t target[MAX_PATH], backup[MAX_PATH], staged[MAX_PATH], owned[MAX_PATH];
static bool PathExists(const wchar_t *p) {return GetFileAttributesW(p)!=INVALID_FILE_ATTRIBUTES;}
static bool Put(HKEY key,const wchar_t *name,DWORD value) {
    return RegSetValueExW(key,name,0,REG_DWORD,reinterpret_cast<const BYTE *>(&value),sizeof(value))==ERROR_SUCCESS;
}
static bool Read(HKEY key,const wchar_t *name,DWORD *value) {
    DWORD size=sizeof(*value);
    return RegGetValueW(key,nullptr,name,RRF_RT_REG_DWORD,nullptr,value,&size)==ERROR_SUCCESS;
}
static bool EnsureSystemFolder(const wchar_t *p) {
    if(!CreateDirectoryW(p,nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS) return false;
    DWORD attr=GetFileAttributesW(p);
    return attr!=INVALID_FILE_ATTRIBUTES && (attr&FILE_ATTRIBUTE_DIRECTORY) && !(attr&FILE_ATTRIBUTE_REPARSE_POINT);
}
static bool SameFile(const wchar_t *a,const wchar_t *b) {
    HANDLE f=CreateFileW(a,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    HANDLE g=CreateFileW(b,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    bool equal=f!=INVALID_HANDLE_VALUE && g!=INVALID_HANDLE_VALUE;
    BYTE x[512],y[512]; DWORD nx,ny;
    while(equal) {
        if(!ReadFile(f,x,sizeof(x),&nx,nullptr) || !ReadFile(g,y,sizeof(y),&ny,nullptr) || nx!=ny) {equal=false;break;}
        if(!nx) break;
        for(DWORD i=0;i<nx;i++) if(x[i]!=y[i]) {equal=false;break;}
    }
    if(f!=INVALID_HANDLE_VALUE) CloseHandle(f);
    if(g!=INVALID_HANDLE_VALUE) CloseHandle(g);
    return equal;
}
static bool PreparePaths(bool forTrial=true) {
    wchar_t system[MAX_PATH],info[MAX_PATH],backgrounds[MAX_PATH],work[MAX_PATH],pattern[MAX_PATH];
    if(!GetSystemDirectoryW(system,MAX_PATH) || !JoinPath(info,system,L"oobe\\info") || !EnsureSystemFolder(info) ||
       !JoinPath(backgrounds,info,L"backgrounds") || !EnsureSystemFolder(backgrounds) ||
       !JoinPath(work,info,L"WallCalendar2027Trial") || !EnsureSystemFolder(work)) return false;
    if(!JoinPath(target,backgrounds,L"backgroundDefault.jpg") || !JoinPath(backup,work,L"original.jpg") ||
       !JoinPath(owned,work,L"last.jpg") || !JoinPath(staged,work,L"next.jpg") ||
       !JoinPath(pattern,backgrounds,L"background*x*.jpg")) return false;
    if(!forTrial) return true;
    WIN32_FIND_DATAW alternate;
    HANDLE found=FindFirstFileW(pattern,&alternate);
    if(found!=INVALID_HANDLE_VALUE) {FindClose(found);return false;}
    return true;
}
static bool Restore(HKEY settings,bool finished) {
    HKEY state=nullptr; DWORD hadFile=0,hadValue=0,old=0;
    LSTATUS opened=RegOpenKeyExW(HKEY_LOCAL_MACHINE,LegacyBackupKey,0,KEY_READ,&state);
    if(opened==ERROR_FILE_NOT_FOUND) return true;
    if(opened!=ERROR_SUCCESS) return false;
    bool ready=Read(state,L"HadFile",&hadFile) && Read(state,L"HadValue",&hadValue) && Read(state,L"OldValue",&old);
    RegCloseKey(state);
    if(!ready) return false;
    // Preserve a picture installed by another program during the trial.
    if(PathExists(owned) && PathExists(target) && !SameFile(target,owned) &&
       !(hadFile && SameFile(target,backup))) return false;
    if(hadFile) {if(!CopyFileW(backup,target,FALSE)) return false;}
    else if(PathExists(target) && !DeleteFileW(target)) return false;
    if(hadValue) {if(!Put(settings,L"OEMBackground",old)) return false;}
    else {
        LSTATUS result=RegDeleteValueW(settings,L"OEMBackground");
        if(result!=ERROR_SUCCESS && result!=ERROR_FILE_NOT_FOUND) return false;
    }
    if(RegDeleteKeyW(HKEY_LOCAL_MACHINE,LegacyBackupKey)!=ERROR_SUCCESS) return false;
    DeleteFileW(backup); DeleteFileW(owned); DeleteFileW(staged);
    wchar_t work[MAX_PATH];
    if(finished && SUCCEEDED(StringCchCopyW(work,MAX_PATH,backup)) && PathRemoveFileSpecW(work)) RemoveDirectoryW(work);
    return true;
}
static bool SaveOriginal(HKEY settings) {
    DWORD old=0,type=0,len=sizeof(old);
    LSTATUS read=RegQueryValueExW(settings,L"OEMBackground",nullptr,&type,reinterpret_cast<BYTE *>(&old),&len);
    if(read!=ERROR_FILE_NOT_FOUND && (read!=ERROR_SUCCESS || type!=REG_DWORD)) return false;
    bool had=PathExists(target);
    if(had && !CopyFileW(target,backup,FALSE)) return false;
    HKEY state=nullptr;
    if(RegCreateKeyExW(HKEY_LOCAL_MACHINE,LegacyBackupKey,0,nullptr,0,KEY_WRITE,nullptr,&state,nullptr)!=ERROR_SUCCESS) return false;
    bool ok=Put(state,L"HadValue",read==ERROR_SUCCESS) && Put(state,L"OldValue",old) && Put(state,L"HadFile",had);
    if(ok) RegFlushKey(state);
    RegCloseKey(state);
    if(!ok) RegDeleteKeyW(HKEY_LOCAL_MACHINE,LegacyBackupKey);
    return ok;
}
static DWORD Trial(HANDLE parent,HANDLE stop,HANDLE ready) {
    if(!PreparePaths()) return ERROR_NOT_SUPPORTED;
    HKEY settings=nullptr;
    if(RegCreateKeyExW(HKEY_LOCAL_MACHINE,oemKey,0,nullptr,0,KEY_READ|KEY_WRITE,nullptr,&settings,nullptr)!=ERROR_SUCCESS)
        return ERROR_ACCESS_DENIED;
    if(!Restore(settings,false) || !SaveOriginal(settings)) {RegCloseKey(settings);return ERROR_CANNOT_MAKE;}
    HANDLE waits[]={parent,stop}; DWORD result=0;
    wchar_t previous[11]={};
    int lastWidth=0,lastHeight=0;
    while(WaitForMultipleObjects(2,waits,FALSE,0)==WAIT_TIMEOUT) {
        wchar_t day[11];
        int width=GetSystemMetrics(SM_CXSCREEN), height=GetSystemMetrics(SM_CYSCREEN);
        if(width>0 && height>0 && TodayKey(day) &&
           (lstrcmpW(previous,day)!=0 || width!=lastWidth || height!=lastHeight)) {
            if(LockJPEG(day,staged,true) && CopyFileW(staged,owned,FALSE) && CopyFileW(staged,target,FALSE) &&
               Put(settings,L"OEMBackground",1) &&
               RegSetKeyValueW(HKEY_LOCAL_MACHINE,LegacyBackupKey,L"AppliedDay",REG_SZ,day,sizeof(day))==ERROR_SUCCESS) {
                StringCchCopyW(previous,11,day);lastWidth=width;lastHeight=height;SetEvent(ready);
            }
            // Transient failures retry in this already-elevated process.
        }
        if(WaitForMultipleObjects(2,waits,FALSE,10000)!=WAIT_TIMEOUT) break;
    }
    if(!Restore(settings,true)) result=ERROR_CANNOT_MAKE;
    RegCloseKey(settings);
    return result;
}
extern "C" void appEntry() {
    int argc=0; wchar_t **args=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(args && argc==2 && lstrcmpW(args[1],L"--restore-for-uninstall")==0) {
        LocalFree(args);
        HKEY state=nullptr,settings=nullptr;
        LSTATUS check=RegOpenKeyExW(HKEY_LOCAL_MACHINE,LegacyBackupKey,0,KEY_READ,&state);
        if(check==ERROR_FILE_NOT_FOUND || check==ERROR_PATH_NOT_FOUND) ExitProcess(ERROR_SUCCESS);
        if(check!=ERROR_SUCCESS) ExitProcess(check);
        RegCloseKey(state);
        if(IsWindows8OrGreater()) ExitProcess(ERROR_NOT_SUPPORTED);
        HANDLE guard=CreateMutexW(nullptr,TRUE,L"Global\\WallCalendar2027.TrialLock");
        if(!guard || GetLastError()==ERROR_ALREADY_EXISTS) ExitProcess(ERROR_BUSY);
        if(!PreparePaths(false)) ExitProcess(ERROR_PATH_NOT_FOUND);
        check=RegOpenKeyExW(HKEY_LOCAL_MACHINE,oemKey,0,KEY_READ|KEY_WRITE,&settings);
        if(check!=ERROR_SUCCESS) ExitProcess(check);
        bool ok=Restore(settings,true); RegCloseKey(settings);
        ExitProcess(ok?ERROR_SUCCESS:ERROR_CANNOT_MAKE);
    }
    if(IsWindows8OrGreater()) ExitProcess(ERROR_NOT_SUPPORTED);
    int pid=0;
    if(!args || argc!=2 || !StrToIntExW(args[1],STIF_DEFAULT,&pid) || pid<=0) ExitProcess(ERROR_INVALID_PARAMETER);
    LocalFree(args);
    HANDLE mutex=CreateMutexW(nullptr,TRUE,L"Global\\WallCalendar2027.TrialLock");
    if(!mutex || GetLastError()==ERROR_ALREADY_EXISTS) ExitProcess(ERROR_BUSY);
    wchar_t event[80];
    wsprintfW(event,L"Local\\WallCalendar2027.Stop.%u",pid);
    HANDLE stop=OpenEventW(SYNCHRONIZE,FALSE,event);
    wsprintfW(event,L"Local\\WallCalendar2027.Ready.%u",pid);
    HANDLE ready=OpenEventW(EVENT_MODIFY_STATE,FALSE,event);
    HANDLE parent=OpenProcess(SYNCHRONIZE,FALSE,pid);
    if(!parent || !stop || !ready) ExitProcess(ERROR_ACCESS_DENIED);
    Gdiplus::GdiplusStartupInput input; ULONG_PTR token=0;
    if(Gdiplus::GdiplusStartup(&token,&input,nullptr)!=Gdiplus::Ok) ExitProcess(ERROR_NOT_READY);
    DWORD result=Trial(parent,stop,ready);
    Gdiplus::GdiplusShutdown(token);
    CloseHandle(parent);CloseHandle(ready);CloseHandle(stop);ReleaseMutex(mutex);CloseHandle(mutex);
    ExitProcess(result);
}
