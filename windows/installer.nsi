Unicode true
ManifestDPIAware true
ManifestSupportedOS all
RequestExecutionLevel admin
Name "${PRODUCT_NAME}"
OutFile "${STAGE}/WallCalendar-Setup.exe"
InstallDir "$PROGRAMFILES\WallCalendar2027-Sample"
SetCompressor /SOLID lzma
!include MUI2.nsh
!include x64.nsh
!include WinVer.nsh
!define KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\WallCalendar2027Sample"
Var UninstallGuard
!define MUI_ICON "${STAGE}/app.ico"
!define MUI_UNICON "${STAGE}/app.ico"
!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_TEXT "打开壁纸设置"
!define MUI_FINISHPAGE_RUN_FUNCTION StartSettings
!define MUI_WELCOMEPAGE_TITLE "安装${PRODUCT_NAME}"
!define MUI_WELCOMEPAGE_TEXT "可以单独摆放、移动和缩放桌面万年历。薄荷便笺与四款锁屏按日更新。收录 2026 年 12 月 1 日至 31 日。"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "SimpChinese"
VIProductVersion "${VERSION}.0"
VIAddVersionKey /LANG=2052 "ProductName" "${PRODUCT_NAME}"
VIAddVersionKey /LANG=2052 "FileDescription" "${PRODUCT_NAME}安装程序"
VIAddVersionKey /LANG=2052 "FileVersion" "${VERSION}"
VIAddVersionKey /LANG=2052 "LegalCopyright" "卜卜万年历"
Function .onInit
  ${IfNot} ${AtLeastWin7}
    MessageBox MB_OK "需要 Windows 7 或更高版本。"
    Abort
  ${EndIf}
  ${If} ${RunningX64}
    StrCpy $INSTDIR "$PROGRAMFILES64\WallCalendar2027-Sample"
    SetRegView 64
  ${EndIf}
FunctionEnd
Function StartSettings
  SetShellVarContext all
  Exec '"$WINDIR\explorer.exe" "$SMPROGRAMS\${PRODUCT_NAME}.lnk"'
FunctionEnd
Section
  FindWindow $0 "WallCalendar2027.Sample.Settings"
  StrCmp $0 0 ready
  MessageBox MB_OK "请先从系统托盘退出正在运行的壁纸日历。"
  Abort
  ready:
  SetShellVarContext all
  SetOutPath "$INSTDIR"
  ${If} ${IsNativeARM64}
    File "${STAGE}/arm64/*.exe"
  ${ElseIf} ${IsNativeAMD64}
    File "${STAGE}/x64/*.exe"
  ${Else}
    File "${STAGE}/x86/*.exe"
  ${EndIf}
  SetOutPath "$INSTDIR\art\desktop"
  File "${STAGE}/art/desktop/background.png"
  File "${STAGE}/art/desktop/*.jpg"
  SetOutPath "$INSTDIR\art\lock"
  File "${STAGE}/art/lock/*.jpg"
  SetOutPath "$INSTDIR\art\scenes"
  File "${STAGE}/art/scenes/*.jpg"
  SetOutPath "$INSTDIR"
  IfFileExists "$INSTDIR\Uninstall.exe" 0 upgraded
    Delete "$INSTDIR\art\desktop\movable-background.png"
    Delete "$INSTDIR\art\fixed\forest-water.png"
    RMDir "$INSTDIR\art\fixed"
    Delete "$SMPROGRAMS\2027 壁纸日历样图版.lnk"
  upgraded:
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$SMPROGRAMS\${PRODUCT_NAME}.lnk" "$INSTDIR\WallCalendar.exe"
  WriteRegStr HKLM "${KEY}" "DisplayName" "${PRODUCT_NAME}"
  WriteRegStr HKLM "${KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${KEY}" "DisplayIcon" '"$INSTDIR\WallCalendar.exe",0'
  WriteRegStr HKLM "${KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKLM "${KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${KEY}" "NoRepair" 1
SectionEnd
Function un.onInit
  ${If} ${RunningX64}
    SetRegView 64
  ${EndIf}
  ReadRegStr $0 HKLM "${KEY}" "InstallLocation"
  StrCmp $0 "" wrongLocation
  GetFullPathName $0 "$0"
  GetFullPathName $1 "$INSTDIR"
  StrCmp $0 $1 correctLocation
  wrongLocation:
    MessageBox MB_OK|MB_ICONSTOP "请从已安装的壁纸日历或 Windows 应用列表中卸载。" /SD IDOK
    SetErrorLevel 1
    Abort
  correctLocation:
  System::Call 'kernel32::CreateMutexW(p 0,i 0,w "Local\WallCalendar2027.Sample.Uninstall")p.r0 ?e'
  Pop $1
  StrCpy $UninstallGuard $0
  StrCmp $0 0 unable
  StrCmp $1 183 already ready
  unable:
    SetErrorLevel 1
    Abort
  already:
    Abort
  ready:
FunctionEnd

; Called from the removal section, after the user has confirmed. Cancel in the
; confirmation page or at UAC leaves the running application alone.
Function un.StopCalendar
  StrCpy $4 200
  lookup:
    FindWindow $0 "WallCalendar2027.Sample.Settings"
    StrCmp $0 0 noWindow
    System::Call 'user32::GetWindowThreadProcessId(p r0,*i .r1)'
    System::Call 'kernel32::OpenProcess(i 0x100000,i 0,i r1)p.r2'
    StrCmp $2 0 waitAgain
    ClearErrors
    SendMessage $0 0x8003 0 0 $3 /TIMEOUT=15000
    IfErrors closeFailed
    StrCmp $3 2 working
    StrCmp $3 1 0 closeFailed
    System::Call 'kernel32::WaitForSingleObject(p r2,i 15000)i.r3'
    System::Call 'kernel32::CloseHandle(p r2)'
    StrCmp $3 0 stopped failed
  working:
    System::Call 'kernel32::CloseHandle(p r2)'
    Goto waitAgain
  noWindow:
    System::Call 'kernel32::OpenMutexW(i 0x100000,i 0,w "Local\WallCalendar2027.Sample.Window")p.r2'
    StrCmp $2 0 notRunning
    System::Call 'kernel32::CloseHandle(p r2)'
  waitAgain:
    IntOp $4 $4 - 1
    IntCmp $4 0 failed failed
    Sleep 250
    Goto lookup
  closeFailed:
    System::Call 'kernel32::CloseHandle(p r2)'
  failed:
    MessageBox MB_OK|MB_ICONSTOP "程序尚未安全退出。壁纸任务结束后可重新点「一键卸载」。" /SD IDOK
    SetErrorLevel 1
    Abort
  notRunning:
    IfFileExists "$INSTDIR\WallCalendar.exe" 0 stopped
    ClearErrors
    ExecWait '"$INSTDIR\WallCalendar.exe" --clean-profile' $3
    IfErrors failed
    StrCmp $3 0 stopped failed
  stopped:
FunctionEnd

; The native helper checks its own registry view for a saved Windows 7
; background. With no pending backup it exits without changing anything.
Function un.RestoreLock
  IfFileExists "$INSTDIR\LegacyLock.exe" recover 0
  ClearErrors
  ReadRegDWORD $0 HKLM "Software\WallCalendar2027\SampleLockBackup" "HadFile"
  IfErrors done warn
  recover:
    ClearErrors
    ExecWait '"$INSTDIR\LegacyLock.exe" --restore-for-uninstall' $0
    IfErrors warn
    StrCmp $0 0 done
    StrCmp $0 170 busy warn
  busy:
    MessageBox MB_OK|MB_ICONEXCLAMATION "请先结束其他登录会话中的锁屏试用，再卸载。" /SD IDOK
    SetErrorLevel 1
    Abort
  warn:
    MessageBox MB_OKCANCEL|MB_ICONEXCLAMATION "原锁屏尚未还原。继续卸载会保留它的系统备份。" /SD IDCANCEL IDOK done
    SetErrorLevel 1
    Abort
  done:
FunctionEnd

!macro RemoveOwnedFile path
  Delete "${path}"
  IfFileExists "${path}" 0 +4
    MessageBox MB_OK|MB_ICONSTOP "系统未能移除文件，请关闭占用它的程序后再试。$\r$\n${path}" /SD IDOK
    SetErrorLevel 1
    Abort
!macroend
Section "Uninstall"
  SetAutoClose true
  Call un.StopCalendar
  Call un.RestoreLock
  SetShellVarContext all
  !insertmacro RemoveOwnedFile "$INSTDIR\LegacyLock.exe"
  !insertmacro RemoveOwnedFile "$INSTDIR\ModernLock.exe"
  !include "${STAGE}/remove-art.nsh"
  !insertmacro RemoveOwnedFile "$INSTDIR\art\desktop\background.png"
  !insertmacro RemoveOwnedFile "$INSTDIR\art\desktop\movable-background.png"
  !insertmacro RemoveOwnedFile "$INSTDIR\art\fixed\forest-water.png"
  RMDir "$INSTDIR\art\fixed"
  RMDir "$INSTDIR\art\desktop"
  RMDir "$INSTDIR\art\lock"
  RMDir "$INSTDIR\art\scenes"
  RMDir "$INSTDIR\art"
  !insertmacro RemoveOwnedFile "$INSTDIR\WallCalendar.exe"
  !insertmacro RemoveOwnedFile "$SMPROGRAMS\${PRODUCT_NAME}.lnk"
  !insertmacro RemoveOwnedFile "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKLM "${KEY}"
SectionEnd
