// Runs outside the Win7-compatible GUI. WinRT is first available on Windows 8.
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <windows.storage.h>
#include <windows.foundation.h>
#include <wrl/client.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <strsafe.h>

using Microsoft::WRL::ComPtr;
using namespace ABI::Windows::Foundation;
using namespace ABI::Windows::Storage;

// Slots and IID from the Microsoft Windows SDK metadata for ILockScreenStatics.
struct LockStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_OriginalImageFile(IUriRuntimeClass **uri)=0;
    virtual HRESULT STDMETHODCALLTYPE GetImageStream(IInspectable **stream)=0;
    virtual HRESULT STDMETHODCALLTYPE SetImageFileAsync(IStorageFile *file,IAsyncAction **action)=0;
    virtual HRESULT STDMETHODCALLTYPE SetImageStreamAsync(IInspectable *stream,IAsyncAction **action)=0;
};
const GUID LockIID={0x3ee9d3ad,0xb607,0x40ae,{0xb4,0x26,0x76,0x31,0xd9,0x82,0x12,0x69}};
struct StorageStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetFileFromPathAsync(HSTRING path,IAsyncOperation<StorageFile *> **file)=0;
};
const GUID StorageIID={0x5984c710,0xdaf2,0x43c8,{0x8b,0xb4,0xa4,0xd3,0xea,0xcf,0xd0,0x3f}};

static HRESULT Factory(const wchar_t *name,REFIID iid,void **out) {
    HSTRING type=nullptr;
    HRESULT hr=WindowsCreateString(name,lstrlenW(name),&type);
    if(SUCCEEDED(hr)) hr=RoGetActivationFactory(type,iid,out);
    WindowsDeleteString(type);
    return hr;
}
static HRESULT Complete(IInspectable *operation) {
    if(!operation) return E_UNEXPECTED;
    ComPtr<IAsyncInfo> info;
    HRESULT hr=operation->QueryInterface(IID_PPV_ARGS(&info));
    if(FAILED(hr)) return hr;
    ULONGLONG end=GetTickCount64()+15000;
    AsyncStatus status=Started;
    while(SUCCEEDED(hr=info->get_Status(&status)) && status==Started) {
        if(GetTickCount64()>=end) {info->Cancel(); return HRESULT_FROM_WIN32(ERROR_TIMEOUT);}
        Sleep(20);
    }
    if(FAILED(hr)) return hr;
    if(status==Completed) return S_OK;
    HRESULT cause=E_FAIL;
    return SUCCEEDED(info->get_ErrorCode(&cause)) && FAILED(cause)?cause:E_FAIL;
}
static HRESULT SetImage(LockStatics *lock,const wchar_t *path) {
    ComPtr<StorageStatics> storage;
    HRESULT hr=Factory(L"Windows.Storage.StorageFile",StorageIID,
                       reinterpret_cast<void **>(storage.GetAddressOf()));
    if(FAILED(hr)) return hr;
    HSTRING filename=nullptr;
    if(FAILED(hr=WindowsCreateString(path,lstrlenW(path),&filename))) return hr;
    ComPtr<IAsyncOperation<StorageFile *>> load;
    hr=storage->GetFileFromPathAsync(filename,&load); WindowsDeleteString(filename);
    if(FAILED(hr) || FAILED(hr=Complete(load.Get()))) return hr;
    ComPtr<IStorageFile> file;
    if(FAILED(hr=load->GetResults(&file))) return hr;
    ComPtr<IAsyncAction> action;
    if(FAILED(hr=lock->SetImageFileAsync(file.Get(),&action)) || FAILED(hr=Complete(action.Get()))) return hr;
    return action->GetResults();
}
static bool ReadSource(LockStatics *lock,wchar_t *out,size_t capacity) {
    ComPtr<IUriRuntimeClass> uri;
    if(FAILED(lock->get_OriginalImageFile(&uri)) || !uri) return false;
    HSTRING value=nullptr;
    if(FAILED(uri->get_AbsoluteUri(&value))) return false;
    UINT32 length=0;
    const wchar_t *text=WindowsGetStringRawBuffer(value,&length);
    bool ok=length && length<capacity && SUCCEEDED(StringCchCopyNW(out,capacity,text,length));
    WindowsDeleteString(value);
    return ok;
}
// Windows can return its own cached URI. Only a dated file in our directory
// is conclusive by name; for other URIs compare with the last accepted source.
static bool IsOlderFrame(const wchar_t *uri,const wchar_t *expected) {
    wchar_t actual[MAX_PATH];
    DWORD size=ARRAYSIZE(actual);
    if(FAILED(PathCreateFromUrlW(uri,actual,&size,0)) || !lstrcmpiW(actual,expected)) return false;
    const wchar_t *name=PathFindFileNameW(actual);
    if(StrCmpNIW(name,L"scene5-lock-",12)) return false;
    wchar_t directory[MAX_PATH];
    return SUCCEEDED(StringCchCopyW(directory,ARRAYSIZE(directory),expected)) &&
           PathRemoveFileSpecW(actual) && PathRemoveFileSpecW(directory) && !lstrcmpiW(directory,actual);
}
static HRESULT SyncLock(const wchar_t *path,bool verify,bool portable) {
    const wchar_t *key=portable?L"Software\\WallCalendar2027\\Portable":L"Software\\WallCalendar2027\\Sample";
    ComPtr<LockStatics> lock;
    HRESULT hr=Factory(L"Windows.System.UserProfile.LockScreen",LockIID,reinterpret_cast<void **>(lock.GetAddressOf()));
    if(FAILED(hr)) return hr;
    wchar_t source[2048]={};
    if(verify) {
        if(!ReadSource(lock.Get(),source,ARRAYSIZE(source))) return S_OK;
        wchar_t accepted[2048]; DWORD bytes=sizeof(accepted);
        bool known=RegGetValueW(HKEY_CURRENT_USER,key,L"AcceptedLockSource",RRF_RT_REG_SZ,nullptr,accepted,&bytes)==ERROR_SUCCESS;
        if(!IsOlderFrame(source,path) && (!known || !lstrcmpW(accepted,source))) return S_OK;
    }
    hr=SetImage(lock.Get(),path);
    if(FAILED(hr)) return hr;
    if(ReadSource(lock.Get(),source,ARRAYSIZE(source))) {
        if(IsOlderFrame(source,path)) return HRESULT_FROM_WIN32(ERROR_RETRY);
        RegSetKeyValueW(HKEY_CURRENT_USER,key,L"AcceptedLockSource",REG_SZ,source,(lstrlenW(source)+1)*sizeof(wchar_t));
    } else RegDeleteKeyValueW(HKEY_CURRENT_USER,key,L"AcceptedLockSource");
    return S_OK;
}
extern "C" void appEntry() {
    int argc=0; wchar_t **args=CommandLineToArgvW(GetCommandLineW(),&argc);
    HRESULT hr=E_INVALIDARG;
    if(args && argc==4 && (!lstrcmpW(args[1],L"--apply") || !lstrcmpW(args[1],L"--verify")) &&
       (!lstrcmpW(args[3],L"installed") || !lstrcmpW(args[3],L"portable")) &&
       SUCCEEDED(hr=RoInitialize(RO_INIT_MULTITHREADED))) {
        hr=SyncLock(args[2],!lstrcmpW(args[1],L"--verify"),!lstrcmpW(args[3],L"portable"));
        RoUninitialize();
    }
    if(args) LocalFree(args);
    ExitProcess(static_cast<UINT>(hr));
}
