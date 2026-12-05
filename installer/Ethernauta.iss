; Inno Setup script for the Ethernauta Windows installer (VST3 + Standalone, 64-bit).
; Normally driven by scripts/build-installer.ps1, which passes:
;   /DAppVersion=x.y.z  /DVst3Dir=<...>\Ethernauta.vst3  /DStandaloneExe=<...>\Ethernauta.exe
; Test-only switches (never used for released installers):
;   /DTestInstall            install without admin rights (PrivilegesRequired=lowest)
;   /DVstDir="{app}\VST3"    redirect the VST3 install folder (default {commoncf64}\VST3)

; Where the corresponding source code is published (AGPL-3.0 section 13 / 6). Change here only.
#define SourceUrl "https://github.com/Abaranasia/Ethernauta"

#ifndef AppVersion
  #define AppVersion "0.0.0-local"
#endif
#ifndef VstDir
  #define VstDir "{commoncf64}\VST3"
#endif
#ifndef Vst3Dir
  #error Vst3Dir is required: pass /DVst3Dir=<path to Ethernauta.vst3 bundle folder>
#endif
#ifndef StandaloneExe
  #error StandaloneExe is required: pass /DStandaloneExe=<path to Ethernauta.exe>
#endif

[Setup]
; AppId identifies this product for upgrades and uninstall. It must NEVER change once released
; (same rule as the plugin identity and the parameter IDs). The doubled brace is Inno's escape.
AppId={{0BEC36F0-E5F5-4574-83A2-55EB106D3E3E}
AppName=Ethernauta
AppVersion={#AppVersion}
AppPublisher=Alter
AppPublisherURL={#SourceUrl}
AppSupportURL={#SourceUrl}
AppUpdatesURL={#SourceUrl}/releases
DefaultDirName={autopf}\Ethernauta
DisableProgramGroupPage=yes
DisableDirPage=auto
LicenseFile={#SourcePath}\..\LICENSE
OutputDir={#SourcePath}\Output
OutputBaseFilename=Ethernauta-{#AppVersion}-Windows-x64-Setup
UninstallDisplayName=Ethernauta {#AppVersion}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
#ifdef TestInstall
PrivilegesRequired=lowest
#else
PrivilegesRequired=admin
#endif

[Messages]
WelcomeLabel2=This will install [name/ver] on your computer.%n%nEthernauta is free software under the GNU AGPL-3.0-or-later. Its source code is available at:%n{#SourceUrl}%n%nIt is recommended that you close your DAW before continuing.

[Components]
Name: "vst3"; Description: "VST3 plugin"; Types: full custom
Name: "standalone"; Description: "Standalone application"; Types: full custom

[Types]
Name: "full"; Description: "Full installation"
Name: "custom"; Description: "Custom installation"; Flags: iscustom

[Files]
; Documents always go to {app}, even when only the VST3 component is chosen.
Source: "{#SourcePath}\..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourcePath}\..\THIRD_PARTY_NOTICES.md"; DestDir: "{app}"; Flags: ignoreversion
; The JUCE VST3 on Windows is a folder bundle: copy it whole.
Source: "{#Vst3Dir}\*"; DestDir: "{#VstDir}\Ethernauta.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#StandaloneExe}"; DestDir: "{app}"; DestName: "Ethernauta.exe"; Components: standalone; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\Ethernauta"; Filename: "{app}\Ethernauta.exe"; Components: standalone

[UninstallDelete]
; Belt and braces: make sure the whole VST3 bundle folder is gone after uninstall.
Type: filesandordirs; Name: "{#VstDir}\Ethernauta.vst3"; Components: vst3
