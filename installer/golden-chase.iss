; Установщик «Золотой погони» (Inno Setup 6)
; Сборка: ISCC.exe installer\golden-chase.iss
; Кладёт GoldenChase.exe рядом с папкой assets, чтобы игра играла твои WAV-звуки.

#define MyAppName "Золотая погоня"
#define MyAppVersion "1.0"
#define MyAppExeName "GoldenChase.exe"

[Setup]
AppId={{8E1A5B2C-7D3F-4A6B-9C55-1F2E3D4C5B6A}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher=Golden Chase
DefaultDirName={autopf}\GoldenChase
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
OutputDir=C:\Temp\opencode
OutputBaseFilename=GoldenChaseSetup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
SetupIconFile=..\cpp\app.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible

[Languages]
Name: "russian"; MessagesFile: "compiler:Languages\Russian.isl"

[Tasks]
Name: "desktopicon"; Description: "Создать ярлык на рабочем столе"; GroupDescription: "Дополнительно:"

[Files]
Source: "..\GoldenChase.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\assets\*"; DestDir: "{app}\assets"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "Запустить {#MyAppName}"; Flags: nowait postinstall skipifsilent
