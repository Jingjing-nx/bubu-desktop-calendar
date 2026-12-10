#include "package_paths.h"
#include <shellapi.h>
#include <strsafe.h>

static const wchar_t *NativeProgram() {
    using QueryMachine=BOOL (WINAPI *)(HANDLE,USHORT *,USHORT *);
    auto query=(QueryMachine)GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"IsWow64Process2");
    USHORT process=0,machine=0;
    if(!query || !query(GetCurrentProcess(),&process,&machine)) {
        SYSTEM_INFO info={};GetNativeSystemInfo(&info);
        switch(info.wProcessorArchitecture) {
        case PROCESSOR_ARCHITECTURE_INTEL: machine=IMAGE_FILE_MACHINE_I386;break;
        case PROCESSOR_ARCHITECTURE_AMD64: machine=IMAGE_FILE_MACHINE_AMD64;break;
        case PROCESSOR_ARCHITECTURE_ARM64: machine=IMAGE_FILE_MACHINE_ARM64;break;
        }
    }
    switch(machine) {
    case IMAGE_FILE_MACHINE_I386: return L"bin\\x86\\WallCalendar.exe";
    case IMAGE_FILE_MACHINE_AMD64: return L"bin\\x64\\WallCalendar.exe";
    case IMAGE_FILE_MACHINE_ARM64: return L"bin\\arm64\\WallCalendar.exe";
    default: return nullptr;
    }
}

extern "C" void appEntry() {
    int count=0;wchar_t **args=CommandLineToArgvW(GetCommandLineW(),&count);
    bool login=args && count==2 && !lstrcmpW(args[1],L"--daily-login");
    if(args) LocalFree(args);
    const wchar_t *relative=NativeProgram();
    wchar_t program[MAX_PATH],art[MAX_PATH],command[MAX_PATH+24];
    STARTUPINFOW si={sizeof(si)};PROCESS_INFORMATION child={};
    if(relative && AppFile(program,relative) && AppFile(art,L"art\\desktop\\background.png") && PathFileExistsW(art) &&
       SUCCEEDED(StringCchPrintfW(command,ARRAYSIZE(command),L"\"%s\"%s",program,login?L" --daily-login":L"")) &&
       CreateProcessW(program,command,nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&child)) {
        CloseHandle(child.hThread);CloseHandle(child.hProcess);ExitProcess(0);
    }
    if(!login) MessageBoxW(nullptr,relative?L"请把整个 ZIP 解压到同一个文件夹，再双击「卜卜万年历.exe」。":L"这台电脑的处理器不在本版支持范围内。",
                           BUBU_APP_NAME,MB_OK|MB_ICONINFORMATION);
    ExitProcess(1);
}
