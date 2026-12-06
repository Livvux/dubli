; Per-user Windows installer for Dubli.
;
; Built by .github/workflows/windows.yml, which passes the version and the
; output directory in on the command line:
;
;   ISCC.exe /DMyAppVersion=0.1.0-alpha.5 /DMyOutputDir=<repo>\dist dubli.iss
;
; PrivilegesRequired=none means no administrator prompt: everything is
; installed into the user's own profile, which is where the VST3 standard
; expects per-user plugins.
;
; There is no [Languages] section on purpose. Inno Setup 6.7 ships English as
; the built-in default (Default.isl) and no longer has Languages\English.isl,
; so naming that file fails to compile. Without the section the installer is
; English, which is what this release is.

#define MyAppName "Dubli"

#ifndef MyAppVersion
  #define MyAppVersion "0.0.0-dev"
#endif

#ifndef MyOutputDir
  #define MyOutputDir "dist"
#endif

[Setup]
AppId={{8E7B2F1C-4C1E-4B0A-9E2B-6A4E5D3C7A91}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppName}
DefaultDirName={userpf}\{#MyAppName}
DefaultGroupName={#MyAppName}
PrivilegesRequired=none
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
OutputDir={#MyOutputDir}
OutputBaseFilename=Dubli-{#MyAppVersion}-windows-x64-setup

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Additional icons:"

[Files]
; The VST3 bundle is a directory on Windows; it goes to the per-user VST3
; location that hosts such as Cubase, Reaper and Ableton look in.
Source: "..\..\build\plugin\Dubli_artefacts\Release\VST3\Dubli.vst3\*"; DestDir: "{localappdata}\Programs\Common\VST3\Dubli.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "..\..\build\app\DubliApp_artefacts\Release\Dubli.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\Dubli.exe"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\Dubli.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\Dubli.exe"; Description: "Start {#MyAppName}"; Flags: nowait postinstall skipifsilent
