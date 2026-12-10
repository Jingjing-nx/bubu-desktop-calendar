#pragma once
#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>

#ifdef BUBU_PORTABLE
static constexpr bool PortableBuild=true;
#else
static constexpr bool PortableBuild=false;
#endif
static constexpr wchar_t PortableLauncher[]=L"卜卜万年历.exe";

inline constexpr wchar_t LegacyBackupKey[]=L"SOFTWARE\\WallCalendar2027\\SampleLockBackup";

inline bool JoinPath(wchar_t *out,const wchar_t *parent,const wchar_t *name) {
    return PathCombineW(out,parent,name)!=nullptr;
}
inline bool ModuleFolder(wchar_t *folder) {
    DWORD n=GetModuleFileNameW(nullptr,folder,MAX_PATH);
    return n && n<MAX_PATH && PathRemoveFileSpecW(folder);
}
inline bool AppFile(wchar_t *out,const wchar_t *name) {
    wchar_t folder[MAX_PATH];
    return ModuleFolder(folder) && JoinPath(out,folder,name);
}
inline bool PackageFile(wchar_t *out,const wchar_t *name) {
    wchar_t folder[MAX_PATH];
    if(!ModuleFolder(folder)) return false;
    // Portable helpers live in bin/<architecture> and share one copy of the art.
    if(PortableBuild && (!PathRemoveFileSpecW(folder) || !PathRemoveFileSpecW(folder))) return false;
    return JoinPath(out,folder,name);
}
inline bool CacheFolder(wchar_t *out,bool create=true) {
    wchar_t appdata[MAX_PATH];
    const wchar_t *name=PortableBuild?L"WallCalendar2027-Portable":L"WallCalendar2027-Sample";
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,appdata)) || !JoinPath(out,appdata,name)) return false;
    return !create || CreateDirectoryW(out,nullptr) || GetLastError()==ERROR_ALREADY_EXISTS;
}
inline bool InProgramFiles(const wchar_t *path) {
    const wchar_t *names[]={L"ProgramFiles",L"ProgramFiles(x86)",L"ProgramW6432"};
    for(const wchar_t *name:names) {
        wchar_t root[MAX_PATH];
        DWORD n=GetEnvironmentVariableW(name,root,MAX_PATH);
        if(n && n<MAX_PATH && PathIsPrefixW(root,path)) return true;
    }
    return false;
}
inline bool PortableProfile(wchar_t *out) {
    if(PackageFile(out,L"便携设置.ini") && !InProgramFiles(out)) {
        HANDLE f=CreateFileW(out,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
        if(f!=INVALID_HANDLE_VALUE) {CloseHandle(f);return true;}
    }
    // Read-only media also work. Live wallpaper files must survive drive removal.
    wchar_t cache[MAX_PATH];
    return CacheFolder(cache) && JoinPath(out,cache,L"便携设置.ini");
}
