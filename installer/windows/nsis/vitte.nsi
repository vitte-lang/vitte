; SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
; VITTEFOUNDATION PUBLIC LICENSE
; Version 1.0 — 2026
; Copyright (C) 2026 VitteFoundation
; https://vitte-lang.org/

Unicode true
ManifestDPIAware true
SetCompressor /SOLID lzma
RequestExecutionLevel user

!ifndef STAGE_ROOT
!error "Pass STAGE_ROOT as a validated Windows payload directory."
!endif
!ifndef PRODUCT_VERSION
!error "Pass PRODUCT_VERSION from the repository VERSION file."
!endif
!ifndef OUTPUT_FILE
!error "Pass OUTPUT_FILE."
!endif
!ifndef LICENSE_FILE
!error "Pass LICENSE_FILE containing the project and GPL license texts."
!endif

!define MUI_ICON "resources\vitte.ico"
!define MUI_UNICON "resources\vitte.ico"
!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "Sections.nsh"
!include "FileFunc.nsh"
!include "WinMessages.nsh"
!include "UserInfo.nsh"
!include "nsDialogs.nsh"
!include "x64.nsh"

!define PRODUCT_NAME "Vitte"
!define PRODUCT_PUBLISHER "VitteFoundation"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Vitte"

Name "${PRODUCT_NAME} ${PRODUCT_VERSION}"
OutFile "${OUTPUT_FILE}"
InstallDir "$LOCALAPPDATA\Programs\Vitte"
ShowInstDetails show
ShowUninstDetails show
BrandingText "Vitte Foundation"

Var InstallScope
Var ScopeDialog
Var ScopeUserRadio
Var ScopeMachineRadio
Var ScopeSelection
Var Elevated
Var PowerShell

!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TITLE "Install Vitte"
!define MUI_WELCOMEPAGE_TEXT "Vitte is a compiler and runtime for the Vitte language. This package contains the validated x86_64 LLVM compiler. Library packages are installed separately; x86_64 MinGW-w64 GCC is required to build programs."
!define MUI_FINISHPAGE_TITLE "Vitte is installed"
!define MUI_FINISHPAGE_TEXT "Open a new PowerShell window so PATH changes take effect. Run vittec.exe -h for compiler options. Documentation is at $INSTDIR\share\vitte\README.md when selected."

!insertmacro MUI_PAGE_WELCOME
Page custom ScopePage ScopeLeave
Page custom PrerequisitesPage
!insertmacro MUI_PAGE_LICENSE "${LICENSE_FILE}"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_UNPAGE_FINISH
!insertmacro MUI_LANGUAGE "English"

Section -ValidateDestination
    SetOutPath "$PLUGINSDIR\payload"
    File /r "${STAGE_ROOT}\*"
SectionEnd

!include "components.nsh"

Section -PostInstall
    StrCpy $1 ""
    SectionGetFlags ${SEC_DOCS} $2
    IntOp $2 $2 & ${SF_SELECTED}
    ${If} $2 == 0
        StrCpy $1 "$1 -ExcludeDocumentation"
    ${EndIf}
    SectionGetFlags ${SEC_EXAMPLES} $2
    IntOp $2 $2 & ${SF_SELECTED}
    ${If} $2 == 0
        StrCpy $1 "$1 -ExcludeExamples"
    ${EndIf}
    ExecWait '"$PowerShell" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -WindowStyle Hidden -File "$PLUGINSDIR\payload\share\vitte\installer\install-payload.ps1" -Payload "$PLUGINSDIR\payload" -Prefix "$INSTDIR" -Scope "$InstallScope" -Yes -Silent -PowerShellUninstaller -NsisUninstaller$1' $0
    ${If} $0 != 0
        MessageBox MB_ICONSTOP "Vitte was not installed. The validated payload was removed and the destination was left unchanged. Review the installer log for details."
        Abort
    ${EndIf}
    ClearErrors
    WriteUninstaller "$PLUGINSDIR\vitte-uninstall.exe"
    IfErrors nsis_uninstaller_failed
    CopyFiles /SILENT "$PLUGINSDIR\vitte-uninstall.exe" "$INSTDIR\uninstall.exe"
    IfErrors nsis_uninstaller_failed
    ${If} $InstallScope == "Machine"
        WriteRegStr HKLM "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe" /SCOPE=Machine'
        WriteRegStr HKLM "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S /SCOPE=Machine'
    ${Else}
        WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe" /SCOPE=User'
        WriteRegStr HKCU "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S /SCOPE=User'
    ${EndIf}
    Goto nsis_postinstall_done
nsis_uninstaller_failed:
    MessageBox MB_ICONEXCLAMATION "Vitte is installed and PATH is configured, but the graphical uninstaller could not be copied. The PowerShell uninstaller remains registered."
nsis_postinstall_done:
SectionEnd

Section "Uninstall"
    ExecWait '"$PowerShell" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -WindowStyle Hidden -File "$INSTDIR\share\vitte\installer\uninstall.ps1" -Prefix "$INSTDIR" -Silent -Yes' $0
    ${If} $0 != 0
        MessageBox MB_ICONEXCLAMATION "Some Vitte files or settings were preserved. Review the installer log before removing the remaining files."
        Abort
    ${EndIf}
    Delete "$INSTDIR\uninstall.exe"
    RMDir "$INSTDIR"
SectionEnd

Function FindPowerShell
    StrCpy $PowerShell "$WINDIR\Sysnative\WindowsPowerShell\v1.0\powershell.exe"
    IfFileExists "$PowerShell" powerShellReady
    StrCpy $PowerShell "$WINDIR\System32\WindowsPowerShell\v1.0\powershell.exe"
    IfFileExists "$PowerShell" powerShellReady
    MessageBox MB_ICONSTOP "Windows PowerShell 5.1 is required to safely configure Vitte."
    Abort
powerShellReady:
FunctionEnd

Function un.FindPowerShell
    StrCpy $PowerShell "$WINDIR\Sysnative\WindowsPowerShell\v1.0\powershell.exe"
    IfFileExists "$PowerShell" unPowerShellReady
    StrCpy $PowerShell "$WINDIR\System32\WindowsPowerShell\v1.0\powershell.exe"
    IfFileExists "$PowerShell" unPowerShellReady
    MessageBox MB_ICONSTOP "Windows PowerShell 5.1 is required to safely remove Vitte."
    Abort
unPowerShellReady:
FunctionEnd

Function .onInit
    ${IfNot} ${RunningX64}
        MessageBox MB_ICONSTOP "This Vitte package supports x64 Windows only."
        Abort
    ${EndIf}
    SetRegView 64
    ReadEnvStr $0 "PROCESSOR_ARCHITEW6432"
    ${If} $0 == "ARM64"
        MessageBox MB_ICONSTOP "Windows on ARM64 is not validated for this x64 package."
        Abort
    ${EndIf}
    Call FindPowerShell
    ${GetParameters} $0
    ${GetOptions} $0 "/SCOPE=" $1
    ${If} $1 == "Machine"
        StrCpy $InstallScope "Machine"
        StrCpy $INSTDIR "$PROGRAMFILES64\Vitte"
    ${Else}
        StrCpy $InstallScope "User"
        StrCpy $INSTDIR "$LOCALAPPDATA\Programs\Vitte"
    ${EndIf}
FunctionEnd

Function ScopePage
    nsDialogs::Create 1018
    Pop $ScopeDialog
    ${If} $ScopeDialog == error
        Abort
    ${EndIf}
    ${NSD_CreateLabel} 0 0 100% 24u "Choose whether Vitte is available to this Windows account or every user."
    Pop $0
    ${NSD_CreateRadioButton} 8u 34u 95% 18u "Install for the current user (no administrator rights)"
    Pop $ScopeUserRadio
    ${NSD_CreateRadioButton} 8u 60u 95% 18u "Install for all users (administrator rights required)"
    Pop $ScopeMachineRadio
    ${If} $InstallScope == "Machine"
        ${NSD_Check} $ScopeMachineRadio
    ${Else}
        ${NSD_Check} $ScopeUserRadio
    ${EndIf}
    nsDialogs::Show
FunctionEnd

Function PrerequisitesPage
    nsDialogs::Create 1018
    Pop $ScopeDialog
    ${If} $ScopeDialog == error
        Abort
    ${EndIf}
    ${NSD_CreateLabel} 0 0 100% 34u "This installer requires a validated Windows x64 payload. LLVM runtime is included; x86_64 MinGW-w64 GCC and its runtime libraries must be installed separately to build programs. Library packages are installed separately. This installer does not install shared build tools."
    Pop $0
    ${NSD_CreateLabel} 0 48u 100% 44u "An administrator is needed only for an all-users install. This package never changes PowerShell execution policy. Open a new PowerShell window after installation to load the updated PATH."
    Pop $0
    nsDialogs::Show
FunctionEnd

Function ScopeLeave
    ${NSD_GetState} $ScopeMachineRadio $ScopeSelection
    ${If} $ScopeSelection == ${BST_CHECKED}
        StrCpy $InstallScope "Machine"
        StrCpy $INSTDIR "$PROGRAMFILES64\Vitte"
        UserInfo::GetAccountType
        Pop $Elevated
        ${If} $Elevated != "Admin"
            MessageBox MB_ICONINFORMATION|MB_OKCANCEL "Windows will ask for administrator approval to install for all users." IDOK +2
            Abort
            IfSilent 0 +3
                ExecShell "runas" "$EXEPATH" "/S /SCOPE=Machine /D=$\"$INSTDIR$\""
                Abort
            ExecShell "runas" "$EXEPATH" "/SCOPE=Machine /D=$\"$INSTDIR$\""
            Abort
        ${EndIf}
    ${Else}
        StrCpy $InstallScope "User"
        StrCpy $INSTDIR "$LOCALAPPDATA\Programs\Vitte"
    ${EndIf}
FunctionEnd

Function un.onInit
    SetRegView 64
    ReadEnvStr $0 "PROCESSOR_ARCHITEW6432"
    ${If} $0 == "ARM64"
        MessageBox MB_ICONSTOP "Windows on ARM64 is not supported by this package."
        Abort
    ${EndIf}
    Call un.FindPowerShell
    ${GetParameters} $0
    ${GetOptions} $0 "/SCOPE=" $InstallScope
    ${If} $InstallScope == "Machine"
        UserInfo::GetAccountType
        Pop $Elevated
        ${If} $Elevated != "Admin"
            IfSilent 0 +3
                ExecShell "runas" "$EXEPATH" "/S /SCOPE=Machine"
                Abort
            ExecShell "runas" "$EXEPATH" "/SCOPE=Machine"
            Abort
        ${EndIf}
    ${EndIf}
FunctionEnd
