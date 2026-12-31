; SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
; VITTEFOUNDATION PUBLIC LICENSE
; Version 1.0 — 2026
; Copyright (C) 2026 VitteFoundation
; https://vitte-lang.org/

Unicode true
ManifestDPIAware true
SetCompressor /SOLID lzma
RequestExecutionLevel user

!ifndef PRODUCT_VERSION
!error "Pass PRODUCT_VERSION from VERSION."
!endif
!ifndef STAGE_ROOT
!error "Pass STAGE_ROOT."
!endif
!ifndef OUTPUT_FILE
!error "Pass OUTPUT_FILE."
!endif
!ifndef LICENSE_FILE
!error "Pass LICENSE_FILE."
!endif
!ifndef UNINSTALL_INCLUDE
!error "Pass UNINSTALL_INCLUDE."
!endif
!ifndef SOURCE_ROOT
!error "Pass SOURCE_ROOT."
!endif

!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "StrFunc.nsh"
!include "WinMessages.nsh"
!include "x64.nsh"
${Using:StrFunc} StrStr
${Using:StrFunc} UnStrRep

!define PRODUCT_NAME "Vitte"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Vitte"
!define MUI_ICON "${SOURCE_ROOT}/installer/windows/nsis/resources/vitte.ico"
!define MUI_UNICON "${SOURCE_ROOT}/installer/windows/nsis/resources/vitte.ico"
!define MUI_WELCOMEPAGE_TITLE "Install Vitte ${PRODUCT_VERSION}"
!define MUI_WELCOMEPAGE_TEXT "This single-user x64 installer includes the Vitte LLVM compiler, runtime, launchers, documentation and licenses. MinGW-w64 x86_64 GCC is required separately to build programs."
!define MUI_FINISHPAGE_TITLE "Vitte is installed"
!define MUI_FINISHPAGE_TEXT "Open a new PowerShell window and run vitte version. Build and run commands require MinGW-w64 x86_64 GCC on PATH."

Name "${PRODUCT_NAME} ${PRODUCT_VERSION} (Windows x64 experimental)"
OutFile "${OUTPUT_FILE}"
InstallDir "$LOCALAPPDATA\Programs\Vitte"
InstallDirRegKey HKCU "${UNINSTALL_KEY}" "InstallLocation"
ShowInstDetails show
ShowUninstDetails show
BrandingText "Vitte Foundation - experimental Docker x64 build"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${LICENSE_FILE}"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_UNPAGE_FINISH
!insertmacro MUI_LANGUAGE "English"

Function .onInit
    ${IfNot} ${RunningX64}
        MessageBox MB_ICONSTOP "This Vitte installer supports x64 Windows only."
        Abort
    ${EndIf}
    ReadEnvStr $0 "PROCESSOR_ARCHITEW6432"
    ${If} $0 == "ARM64"
        MessageBox MB_ICONSTOP "Windows ARM64 is not supported by this experimental x64 installer."
        Abort
    ${EndIf}
FunctionEnd

Section "Vitte compiler, runtime and documentation" SEC_VITTE
    SetOutPath "$INSTDIR"
    File /r "${STAGE_ROOT}/*"

    ReadRegStr $2 HKCU "${UNINSTALL_KEY}" "InstallLocation"
    ${If} $2 == "$INSTDIR"
        ReadRegStr $0 HKCU "${UNINSTALL_KEY}" "PreviousVitteHome"
        ReadRegDWORD $3 HKCU "${UNINSTALL_KEY}" "PathAddedByInstaller"
    ${Else}
        ReadRegStr $0 HKCU "Environment" "VITTE_HOME"
        ReadRegStr $1 HKCU "Environment" "Path"
        ${StrStr} $2 $1 "$INSTDIR\bin"
        ${If} $2 == ""
            StrCpy $3 1
        ${Else}
            StrCpy $3 0
        ${EndIf}
    ${EndIf}

    WriteUninstaller "$INSTDIR\uninstall.exe"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "Vitte ${PRODUCT_VERSION} (Windows x64 experimental)"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${PRODUCT_VERSION}"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "Publisher" "Vitte Foundation"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
    WriteRegStr HKCU "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
    WriteRegStr HKCU "${UNINSTALL_KEY}" "VitteVersion" "${PRODUCT_VERSION}"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "PreviousVitteHome" "$0"
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "PathAddedByInstaller" $3

    WriteRegStr HKCU "Environment" "VITTE_HOME" "$INSTDIR"
    ReadRegStr $0 HKCU "Environment" "Path"
    ${StrStr} $1 $0 "$INSTDIR\bin"
    ${If} $1 == ""
        ${If} $0 == ""
            StrCpy $0 "$INSTDIR\bin"
        ${Else}
            StrCpy $0 "$0;$INSTDIR\bin"
        ${EndIf}
        WriteRegExpandStr HKCU "Environment" "Path" "$0"
    ${EndIf}
    SendMessage ${HWND_BROADCAST} ${WM_SETTINGCHANGE} 0 "STR:Environment"
SectionEnd

Section "Uninstall"
    ReadRegDWORD $3 HKCU "${UNINSTALL_KEY}" "PathAddedByInstaller"
    ${If} $3 == 1
        ReadRegStr $0 HKCU "Environment" "Path"
        ${UnStrRep} $0 $0 "$INSTDIR\bin;" ""
        ${UnStrRep} $0 $0 ";$INSTDIR\bin" ""
        ${If} $0 == "$INSTDIR\bin"
            StrCpy $0 ""
        ${EndIf}
        ${If} $0 == ""
            DeleteRegValue HKCU "Environment" "Path"
        ${Else}
            WriteRegExpandStr HKCU "Environment" "Path" "$0"
        ${EndIf}
    ${EndIf}
    ReadRegStr $1 HKCU "Environment" "VITTE_HOME"
    ${If} $1 == "$INSTDIR"
        ReadRegStr $2 HKCU "${UNINSTALL_KEY}" "PreviousVitteHome"
        ${If} $2 == ""
            DeleteRegValue HKCU "Environment" "VITTE_HOME"
        ${Else}
            WriteRegStr HKCU "Environment" "VITTE_HOME" "$2"
        ${EndIf}
    ${EndIf}
    !include "${UNINSTALL_INCLUDE}"
    Delete "$INSTDIR\uninstall.exe"
    RMDir "$INSTDIR"
    DeleteRegKey HKCU "${UNINSTALL_KEY}"
    SendMessage ${HWND_BROADCAST} ${WM_SETTINGCHANGE} 0 "STR:Environment"
SectionEnd

Function un.onInit
    ReadEnvStr $0 "PROCESSOR_ARCHITEW6432"
    ${If} $0 == "ARM64"
        MessageBox MB_ICONSTOP "This experimental package does not support Windows ARM64."
        Abort
    ${EndIf}
FunctionEnd
