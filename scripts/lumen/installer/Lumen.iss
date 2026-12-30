; Lumen per-user installer. Compile only from the audited clean payload.
; No downloads, profile migration, user-data deletion, shell hooks or MCP setup.
#if VER < EncodeVer(6, 7, 0)
  #error Inno Setup 6.7 or newer is required for the black wizard background.
#endif
#ifndef LumenVersion
  #error Define LumenVersion.
#endif
#ifndef FilesInclude
  #error Define FilesInclude using installer/payload.py.
#endif
#ifndef ArtworkRoot
  #error Define ArtworkRoot.
#endif
#ifndef SourceRoot
  #error Define SourceRoot.
#endif

[Setup]
AppId={{33C87056-1A6A-49C8-BFEF-C7B07C525FA3}
AppName=Lumen
AppVersion={#LumenVersion}
AppVerName=Lumen {#LumenVersion}
AppPublisher=Lumen
AppSupportURL=https://t.me/Project_Lumen
VersionInfoVersion={#LumenFileVersion}
VersionInfoDescription=Lumen AMOLED Installer
VersionInfoProductName=Lumen
VersionInfoCopyright=Copyright (C) 2026 Lumen Contributors. GPL-3.0-only.
DefaultDirName={localappdata}\Programs\Lumen
DefaultGroupName=Lumen
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
DisableWelcomePage=no
DisableDirPage=no
DisableProgramGroupPage=yes
DisableReadyPage=yes
UsePreviousTasks=yes
UninstallDisplayIcon={app}\lumen.exe
UninstallDisplayName=Lumen
UninstallLogMode=append
CloseApplications=no
RestartApplications=no
AlwaysRestart=no
RestartIfNeededByRun=no
WizardStyle=modern dark hidebevels
WizardBackColor=#000000
WizardSizePercent=110
SetupIconFile={#SourceRoot}\program_info\lumen.ico
WizardImageFile={#ArtworkRoot}\wizard.png
WizardImageBackColor=#000000
WizardSmallImageFile={#ArtworkRoot}\header.png
WizardSmallImageBackColor=#000000
OutputBaseFilename=Lumen-Setup-{#LumenVersion}
Compression=lzma2/max
SolidCompression=yes
LZMAUseSeparateProcess=yes
LZMABlockSize=8192
LZMANumBlockThreads=2
DiskSpanning=no
SetupLogging=no
DisableStartupPrompt=yes
ShowLanguageDialog=yes
LanguageDetectionMethod=uilanguage
UsePreviousLanguage=yes

[Languages]
Name: "ru"; MessagesFile: "compiler:Languages\Russian.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "uk"; MessagesFile: "compiler:Languages\Ukrainian.isl"

[LangOptions]
DialogFontName=Segoe UI
DialogFontSize=10

[Messages]
ru.WelcomeLabel1=Lumen
ru.WelcomeLabel2=Лаунчер Minecraft Java
ru.SelectDirLabel3=Выберите папку для файлов программы. Данные Minecraft будут храниться отдельно.
ru.SelectTasksLabel2=Где создать ярлыки Lumen?
ru.WizardSelectTasks=Ярлыки
ru.SelectTasksDesc=Выберите нужные ярлыки и нажмите «Установить».
ru.FinishedHeadingLabel=Lumen установлен
ru.FinishedLabelNoIcons=Всё готово к первому запуску.%n%nВерсии Minecraft и моды можно добавить в лаунчере. Для скачивания потребуется интернет.
ru.FinishedLabel=Всё готово к первому запуску.%n%nВерсии Minecraft и моды можно добавить в лаунчере. Для скачивания потребуется интернет.
ru.ConfirmUninstall=Удалить файлы программы Lumen?%n%nАккаунты, настройки, версии, моды и миры в папке данных останутся на компьютере.
ru.UninstalledAll=Lumen удалён.%n%nПользовательские данные сохранены.
en.WelcomeLabel1=Lumen
en.WelcomeLabel2=Minecraft Java launcher
en.SelectDirLabel3=Choose a folder for the program. Minecraft data will be stored separately.
en.SelectTasksLabel2=Where should Lumen shortcuts be created?
en.WizardSelectTasks=Shortcuts
en.SelectTasksDesc=Choose your shortcuts, then click Install.
en.FinishedHeadingLabel=Lumen is installed
en.FinishedLabelNoIcons=Ready for your first launch.%n%nAdd Minecraft versions and mods in the launcher. An internet connection is needed for downloads.
en.FinishedLabel=Ready for your first launch.%n%nAdd Minecraft versions and mods in the launcher. An internet connection is needed for downloads.
en.ConfirmUninstall=Remove the Lumen program files?%n%nAccounts, settings, versions, mods and worlds in your data folder will remain on your computer.
en.UninstalledAll=Lumen was removed.%n%nYour personal data has been preserved.
uk.WelcomeLabel1=Lumen
uk.WelcomeLabel2=Лаунчер Minecraft Java
uk.SelectDirLabel3=Оберіть теку для файлів програми. Дані Minecraft зберігатимуться окремо.
uk.SelectTasksLabel2=Де створити ярлики Lumen?
uk.WizardSelectTasks=Ярлики
uk.SelectTasksDesc=Оберіть потрібні ярлики й натисніть «Встановити».
uk.FinishedHeadingLabel=Lumen встановлено
uk.FinishedLabelNoIcons=Усе готово до першого запуску.%n%nВерсії Minecraft і моди можна додати в лаунчері. Для завантажень потрібен інтернет.
uk.FinishedLabel=Усе готово до першого запуску.%n%nВерсії Minecraft і моди можна додати в лаунчері. Для завантажень потрібен інтернет.
uk.ConfirmUninstall=Видалити файли програми Lumen?%n%nОблікові записи, налаштування, версії, моди та світи в теці даних залишаться на комп'ютері.
uk.UninstalledAll=Lumen видалено.%n%nОсобисті дані збережено.

[CustomMessages]
ru.StartMenuShortcut=Ярлык в меню «Пуск»
ru.DesktopShortcut=Ярлык на рабочем столе
ru.ShortcutsGroup=Ярлыки:
ru.LaunchLumen=Запустить Lumen
ru.DataLocation=Данные: %1%nАккаунты и миры сохраняются при обновлении и удалении программы.
ru.UnsafeDestination=Эта папка содержит пользовательские данные, другую программу или является системной папкой/ссылкой. Выберите новую отдельную папку для Lumen. Ничего не было удалено.
ru.LauncherStillRunning=Не удалось дождаться закрытия Lumen. Закройте лаунчер и повторите установку. Ничего не изменено.
en.StartMenuShortcut=Start menu shortcut
en.DesktopShortcut=Desktop shortcut
en.ShortcutsGroup=Shortcuts:
en.LaunchLumen=Launch Lumen
en.DataLocation=Data: %1%nAccounts and worlds are preserved when updating or uninstalling the program.
en.UnsafeDestination=This folder contains personal data, another application, or is a system folder/link. Choose a new separate folder for Lumen. Nothing has been deleted.
en.LauncherStillRunning=Timed out waiting for Lumen to close. Close the launcher and run Setup again. Nothing was changed.
uk.StartMenuShortcut=Ярлик у меню «Пуск»
uk.DesktopShortcut=Ярлик на робочому столі
uk.ShortcutsGroup=Ярлики:
uk.LaunchLumen=Запустити Lumen
uk.DataLocation=Дані: %1%nОблікові записи та світи зберігаються під час оновлення й видалення програми.
uk.UnsafeDestination=Ця тека містить особисті дані, іншу програму або є системною текою/посиланням. Оберіть нову окрему теку для Lumen. Нічого не було видалено.
uk.LauncherStillRunning=Не вдалося дочекатися закриття Lumen. Закрийте лаунчер й повторіть встановлення. Нічого не змінено.

[Tasks]
Name: "startmenuicon"; Description: "{cm:StartMenuShortcut}"; GroupDescription: "{cm:ShortcutsGroup}"
Name: "desktopicon"; Description: "{cm:DesktopShortcut}"; GroupDescription: "{cm:ShortcutsGroup}"; Flags: unchecked

[Files]
#include FilesInclude

[Icons]
Name: "{userprograms}\Lumen\Lumen"; Filename: "{app}\lumen.exe"; WorkingDir: "{app}"; AppUserModelID: "local.lumen.Lumen"; Tasks: startmenuicon
Name: "{userdesktop}\Lumen"; Filename: "{app}\lumen.exe"; WorkingDir: "{app}"; AppUserModelID: "local.lumen.Lumen"; Tasks: desktopicon

[Run]
Filename: "{app}\lumen.exe"; Description: "{cm:LaunchLumen}"; WorkingDir: "{app}"; Flags: nowait postinstall skipifsilent

[Code]
function OpenProcess(Access: LongWord; InheritHandle: Boolean; ProcessId: LongWord): THandle;
  external 'OpenProcess@kernel32.dll stdcall';
function WaitForSingleObject(Handle: THandle; Milliseconds: LongWord): LongWord;
  external 'WaitForSingleObject@kernel32.dll stdcall';
function CloseHandle(Handle: THandle): Boolean;
  external 'CloseHandle@kernel32.dll stdcall';
function GetFileAttributesW(lpFileName: String): LongWord;
  external 'GetFileAttributesW@kernel32.dll stdcall';
function DwmSetWindowAttribute(hWnd: HWND; Attribute: DWORD; var Value: Integer; Size: DWORD): Integer;
  external 'DwmSetWindowAttribute@dwmapi.dll stdcall delayload';

function AtOrBelow(const Path, Root: String): Boolean;
begin
  Result := Pos(Lowercase(AddBackslash(Root)), Lowercase(AddBackslash(Path))) = 1;
end;

function InitializeSetup: Boolean;
var
  ParentId: Integer;
  ParentHandle: THandle;
begin
  Result := True;
  ParentId := StrToIntDef(ExpandConstant('{param:LUMENWAITPID|0}'), 0);
  if ParentId <= 0 then Exit;
  { SYNCHRONIZE only: wait for the updating launcher, never terminate it. }
  ParentHandle := OpenProcess($100000, False, ParentId);
  if ParentHandle = 0 then Exit;
  try
    Result := WaitForSingleObject(ParentHandle, 30000) = 0;
    if not Result then MsgBox(CustomMessage('LauncherStillRunning'), mbError, MB_OK);
  finally
    CloseHandle(ParentHandle);
  end;
end;

function SafeDestination: Boolean;
var
  Target, Parent, DataRoot: String;
  Attributes: LongWord;
  FindRec: TFindRec;
begin
  Target := RemoveBackslashUnlessRoot(ExpandFileName(WizardDirValue));
  DataRoot := ExpandConstant('{userappdata}\Lumen');
  Result := False;
  if (Length(Target) < 5) or (Target = ExtractFileDrive(Target) + '\') or
     AtOrBelow(Target, ExpandConstant('{win}')) or
     AtOrBelow(Target, DataRoot) or AtOrBelow(DataRoot, Target) or
     (CompareText(Target, GetEnv('USERPROFILE')) = 0) or
     (CompareText(Target, ExpandConstant('{localappdata}')) = 0) or
     (CompareText(Target, ExpandConstant('{userdesktop}')) = 0) then Exit;
  Parent := Target;
  while Length(Parent) > 3 do begin
    Attributes := GetFileAttributesW(Parent);
    if (Attributes <> $FFFFFFFF) and ((Attributes and $400) <> 0) then Exit;
    if Parent = ExtractFileDir(Parent) then Break;
    Parent := ExtractFileDir(Parent);
  end;
  if FileExists(Target + '\portable.txt') or DirExists(Target + '\UserData') or
     DirExists(Target + '\instances') or FileExists(Target + '\lumen.cfg') or
     FileExists(Target + '\accounts.json') or FileExists(Target + '\mcp-access.dat') then Exit;
  if DirExists(Target) and not FileExists(Target + '\.lumen-installed') then begin
    if FindFirst(Target + '\*', FindRec) then begin
      try
        repeat
          if (FindRec.Name <> '.') and (FindRec.Name <> '..') then Exit;
        until not FindNext(FindRec);
      finally
        FindClose(FindRec);
      end;
    end;
  end;
  Result := True;
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if CurPageID = wpSelectDir then begin
    Result := SafeDestination;
    if not Result then MsgBox(CustomMessage('UnsafeDestination'), mbError, MB_OK);
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';
  if not SafeDestination then Result := CustomMessage('UnsafeDestination');
end;

procedure BlackTitleBar(Handle: HWND);
var
  Value: Integer;
begin
  if HighContrastActive then Exit;
  try
    Value := 1;
    DwmSetWindowAttribute(Handle, 20, Value, 4);
    Value := $000000;
    DwmSetWindowAttribute(Handle, 35, Value, 4);
    Value := $FFFFFF;
    DwmSetWindowAttribute(Handle, 36, Value, 4);
  except
    { Earlier Windows 10 versions can use the native dark title bar instead. }
  end;
end;

procedure InitializeWizard;
var
  Note, VersionLabel: TNewStaticText;
begin
  BlackTitleBar(WizardForm.Handle);
  WizardForm.WelcomeLabel1.Font.Size := 26;
  WizardForm.WelcomeLabel2.Caption := SetupMessage(msgWelcomeLabel2);
  WizardForm.SelectDirBitmapImage.Visible := False;
  WizardForm.SelectDirLabel.Width := WizardForm.SelectDirLabel.Width +
    WizardForm.SelectDirLabel.Left - WizardForm.DirEdit.Left;
  WizardForm.SelectDirLabel.Left := WizardForm.DirEdit.Left;
  Note := TNewStaticText.Create(WizardForm);
  Note.Parent := WizardForm.SelectDirPage;
  Note.AutoSize := False;
  Note.WordWrap := True;
  Note.Left := WizardForm.DirEdit.Left;
  Note.Top := WizardForm.DirEdit.Top + WizardForm.DirEdit.Height + ScaleY(24);
  Note.Width := WizardForm.SelectDirPage.ClientWidth - Note.Left;
  Note.Height := ScaleY(76);
  Note.Caption := FmtMessage(CustomMessage('DataLocation'), [ExpandConstant('{userappdata}\Lumen')]);
  VersionLabel := TNewStaticText.Create(WizardForm);
  VersionLabel.Parent := WizardForm;
  VersionLabel.Left := ScaleX(18);
  VersionLabel.Top := WizardForm.CancelButton.Top + ScaleY(6);
  VersionLabel.Caption := 'Lumen {#LumenVersion}';
end;

procedure InitializeUninstallProgressForm;
begin
  BlackTitleBar(UninstallProgressForm.Handle);
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if CurPageID = wpSelectTasks then
    WizardForm.NextButton.Caption := SetupMessage(msgButtonInstall);
end;
