; =====================================================================
; EP4MP 附和导线近似平差 - NSIS 安装脚本
; 编译: makensis.exe installer.nsi  -> 输出 ..\dist\EP4MP_Setup_v1.0.0.exe
; 特点: 按用户安装(无需管理员), 开始菜单/桌面快捷方式, 自带卸载器,
;       卸载信息写入"添加或删除程序"
; =====================================================================
Unicode true
!include "MUI2.nsh"

; ---- 基本信息 ----
!define APP_NAME    "EP4MP"
!define APP_NAME_FULL "EP4MP 附和导线近似平差"
!define APP_NAME_EN "EP4MP"
!define APP_VERSION "1.0.0"
!define APP_PUBLISHER "SurveyTools"
!define APP_EXE     "EP4MP.exe"
!define ROOT        "${__FILEDIR__}\..\"

Name "${APP_NAME_FULL}"
OutFile "..\dist\${APP_NAME_EN}_Setup_v${APP_VERSION}.exe"
InstallDir "$LOCALAPPDATA\Programs\${APP_NAME_EN}"
InstallDirRegKey HKCU "Software\${APP_NAME_EN}" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
ShowInstDetails show
ShowUninstDetails show
XPStyle on

; ---- 版本信息 ----
VIProductVersion "1.0.0.0"
VIAddVersionKey /LANG=2052 "ProductName" "${APP_NAME_FULL}"
VIAddVersionKey /LANG=2052 "FileDescription" "${APP_NAME_FULL} 安装程序"
VIAddVersionKey /LANG=2052 "FileVersion" "${APP_VERSION}"
VIAddVersionKey /LANG=2052 "ProductVersion" "${APP_VERSION}"
VIAddVersionKey /LANG=2052 "CompanyName" "${APP_PUBLISHER}"
VIAddVersionKey /LANG=2052 "LegalCopyright" "Copyright (C) 2026 ${APP_PUBLISHER}"

; ---- 安装界面 ----
!define MUI_ABORTWARNING
!define MUI_ICON "${ROOT}\asset\icon.ico"
!define MUI_UNICON "${ROOT}\asset\icon.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP_EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "运行 ${APP_NAME}"
!define MUI_FINISHPAGE_LINK "打开使用说明"
!define MUI_FINISHPAGE_LINK_LOCATION "$INSTDIR\使用说明.txt"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "LICENSE_INSTALL.txt"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

; ---- 卸载界面 ----
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "SimpChinese"

; =====================================================================
; 安装段
; =====================================================================
Section "主程序(必选)" SecMain
    SectionIn RO
    SetOutPath "$INSTDIR"
    File "${ROOT}\bin\EP4MP.exe"
    File "${ROOT}\使用说明.txt"

    ; 开始菜单快捷方式
    CreateDirectory "$SMPROGRAMS\${APP_NAME}"
    CreateShortcut "$SMPROGRAMS\${APP_NAME}\${APP_NAME}.lnk" "$INSTDIR\${APP_EXE}"
    CreateShortcut "$SMPROGRAMS\${APP_NAME}\使用说明.lnk" "$INSTDIR\使用说明.txt"
    CreateShortcut "$SMPROGRAMS\${APP_NAME}\卸载${APP_NAME}.lnk" "$INSTDIR\uninst.exe"

    ; 桌面快捷方式
    CreateShortcut "$DESKTOP\${APP_NAME}.lnk" "$INSTDIR\${APP_EXE}"

    ; 卸载器与注册表信息
    WriteUninstaller "$INSTDIR\uninst.exe"
    WriteRegStr HKCU "Software\${APP_NAME_EN}" "InstallDir" "$INSTDIR"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP_NAME_EN}" \
                     "DisplayName" "${APP_NAME_FULL}"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP_NAME_EN}" \
                     "DisplayVersion" "${APP_VERSION}"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP_NAME_EN}" \
                     "Publisher" "${APP_PUBLISHER}"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP_NAME_EN}" \
                     "DisplayIcon" "$INSTDIR\${APP_EXE}"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP_NAME_EN}" \
                     "UninstallString" '"$INSTDIR\uninst.exe"'
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP_NAME_EN}" \
                     "InstallLocation" "$INSTDIR"
    WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP_NAME_EN}" \
                     "NoModify" 1
    WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP_NAME_EN}" \
                     "NoRepair" 1
SectionEnd

; =====================================================================
; 卸载段
; =====================================================================
Section "Uninstall"
    Delete "$DESKTOP\${APP_NAME}.lnk"
    Delete "$SMPROGRAMS\${APP_NAME}\${APP_NAME}.lnk"
    Delete "$SMPROGRAMS\${APP_NAME}\使用说明.lnk"
    Delete "$SMPROGRAMS\${APP_NAME}\卸载${APP_NAME}.lnk"
    RMDir "$SMPROGRAMS\${APP_NAME}"
    Delete "$INSTDIR\${APP_EXE}"
    Delete "$INSTDIR\使用说明.txt"
    Delete "$INSTDIR\uninst.exe"
    RMDir "$INSTDIR"
    DeleteRegKey HKCU "Software\${APP_NAME_EN}"
    DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP_NAME_EN}"
SectionEnd
