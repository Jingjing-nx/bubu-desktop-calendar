#pragma once
#include "pictures.h"

static const wchar_t *settingsKey=PortableBuild?L"Software\\WallCalendar2027\\Portable":L"Software\\WallCalendar2027\\Sample";
static const wchar_t *installKey=L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\WallCalendar2027Sample";
static const wchar_t *uninstallMutex=L"Local\\WallCalendar2027.Sample.Uninstall";

static bool SetDailyLogin(bool enable) {
    const wchar_t *run=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    const wchar_t *value=PortableBuild?L"WallCalendar2027Portable":L"WallCalendar2027Sample";
    if(!enable) {
        LSTATUS result=RegDeleteKeyValueW(HKEY_CURRENT_USER,run,value);
        return result==ERROR_SUCCESS || result==ERROR_FILE_NOT_FOUND || result==ERROR_PATH_NOT_FOUND;
    }
    wchar_t folder[MAX_PATH],path[MAX_PATH],self[MAX_PATH],command[MAX_PATH+24];
    if(PortableBuild) {
        if(!PackageFile(path,PortableLauncher) || !PathFileExistsW(path)) return false;
    } else {
        DWORD cb=sizeof(folder),len=GetModuleFileNameW(nullptr,self,MAX_PATH);
        if(!len || len>=MAX_PATH || RegGetValueW(HKEY_LOCAL_MACHINE,installKey,L"InstallLocation",RRF_RT_REG_SZ,nullptr,folder,&cb)!=ERROR_SUCCESS ||
           !JoinPath(path,folder,L"WallCalendar.exe") || lstrcmpiW(path,self)!=0) return false;
    }
    if(FAILED(StringCchPrintfW(command,MAX_PATH+24,L"\"%s\" --daily-login",path)) || lstrlenW(command)>=260) return false;
    return RegSetKeyValueW(HKEY_CURRENT_USER,run,value,REG_SZ,command,(lstrlenW(command)+1)*sizeof(wchar_t))==ERROR_SUCCESS;
}

static bool UninstallInProgress() {
    if(PortableBuild) return false;
    HANDLE handle=OpenMutexW(SYNCHRONIZE,FALSE,uninstallMutex);
    if(!handle) return GetLastError()==ERROR_ACCESS_DENIED;
    CloseHandle(handle);
    return true;
}

static bool GeneratedFrame(const wchar_t *name,bool lock) {
    if(lock && !StrCmpNIW(name,L"scene",5) && name[5]>=L'2' && name[5]<=L'5' && !StrCmpNIW(name+6,L"-lock-",6)) name+=7;
    else if(lock && StrCmpNIW(name,L"scene-lock-",11)==0) name+=6;
    if(!lock && (!lstrcmpiW(name,L"fixed-forest-water.bmp") || !lstrcmpiW(name,L"personal-wallpaper.bmp") || !lstrcmpiW(name,L"mint-desktop-a.bmp") || !lstrcmpiW(name,L"mint-desktop-b.bmp") ||
                 !lstrcmpiW(name,L"mint-desktop-c.bmp"))) return true;
    const wchar_t *prefix=lock?L"lock-2027-":L"desktop-2027-";
    if(lock && StrCmpNIW(name,L"lock-2026-12-",13)==0) prefix=L"lock-2026-";
    int length=lstrlenW(prefix);
    if(StrCmpNIW(name,prefix,length)!=0 || lstrlenW(name)<length+9) return false;
    const wchar_t *p=name+length;
    auto digit=[](wchar_t c) {return c>=L'0' && c<=L'9';};
    if(!digit(p[0]) || !digit(p[1]) || p[2]!=L'-' || !digit(p[3]) || !digit(p[4])) return false;
    p+=5;
    if(!lock) return lstrcmpiW(p,L".bmp")==0;
    if(*p++!=L'-' || !digit(*p)) return false;
    while(digit(*p)) ++p;
    if(*p++!=L'x' || !digit(*p)) return false;
    while(digit(*p)) ++p;
    return lstrcmpiW(p,L".jpg")==0;
}

// Keep images that Windows may still be using. Earlier builds did not record
// the last lock image, so their lock JPEGs are retained when its identity is unknown.
static void CleanUserSampleData() {
    SetDailyLogin(false);
    wchar_t cache[MAX_PATH], desktop[MAX_PATH]={}, registryDesktop[MAX_PATH]={}, lastLock[MAX_PATH]={};
    DWORD cb=sizeof(registryDesktop);
    bool haveDesktop=SystemParametersInfoW(SPI_GETDESKWALLPAPER,MAX_PATH,desktop,0) && *desktop;
    bool haveRegistryDesktop=RegGetValueW(HKEY_CURRENT_USER,L"Control Panel\\Desktop",L"Wallpaper",RRF_RT_REG_SZ,
                                           nullptr,registryDesktop,&cb)==ERROR_SUCCESS && *registryDesktop;
    cb=sizeof(lastLock);
    bool haveLock=RegGetValueW(HKEY_CURRENT_USER,settingsKey,L"LastLockFrame",RRF_RT_REG_SZ,
                               nullptr,lastLock,&cb)==ERROR_SUCCESS && GeneratedFrame(lastLock,true);
    if(CacheFolder(cache,false)) {
        // Pin the directory while we clean its immediate files. A junction must
        // never redirect the cleanup to somebody else's directory.
        HANDLE dir=CreateFileW(cache,FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,
                               FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        BY_HANDLE_FILE_INFORMATION info={};
        if(dir!=INVALID_HANDLE_VALUE && GetFileInformationByHandle(dir,&info) &&
           (info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) && !(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)) {
            wchar_t pattern[MAX_PATH];
            WIN32_FIND_DATAW entry={};
            HANDLE found=JoinPath(pattern,cache,L"*")?FindFirstFileW(pattern,&entry):INVALID_HANDLE_VALUE;
            if(found!=INVALID_HANDLE_VALUE) {
                do {
                    if(entry.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) continue;
                    wchar_t path[MAX_PATH];
                    if(!JoinPath(path,cache,entry.cFileName)) continue;
                    if(GeneratedFrame(entry.cFileName,false) && (haveDesktop || haveRegistryDesktop) &&
                       lstrcmpiW(path,desktop)!=0 && lstrcmpiW(path,registryDesktop)!=0) DeleteFileW(path);
                    if(GeneratedFrame(entry.cFileName,true) && haveLock && lstrcmpiW(entry.cFileName,lastLock)!=0) DeleteFileW(path);
                } while(FindNextFileW(found,&entry));
                FindClose(found);
            }
            CloseHandle(dir);
            RemoveDirectoryW(cache); // Succeeds only when nothing remains in it.
        } else if(dir!=INVALID_HANDLE_VALUE) CloseHandle(dir);
    }
    RegDeleteKeyW(HKEY_CURRENT_USER,settingsKey);
}
