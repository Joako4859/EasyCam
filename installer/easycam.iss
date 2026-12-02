; Instalador de EasyCam (Inno Setup 6.7). Se compila con installer\package.ps1.
; Con /DTestRoot=<carpeta> se compila la version de prueba de scripts\test-installer.ps1:
; sin administrador, dentro de esa carpeta y sin tocar la camara ni el celular.

#ifndef AppVersion
  #error Falta /DAppVersion
#endif
#ifndef StageDir
  #error Falta /DStageDir
#endif
#ifndef OutputDir
  #error Falta /DOutputDir
#endif

#ifdef TestRoot
  #define AppGuid "{{6A1E4C9B-2F7D-4B83-9E15-8C3D0A7F5B22}"
  #define AppMutexName "Local\WebcamUsbApp-prueba"
  #define OldDir TestRoot + "\old"
  #define DataDir TestRoot + "\data"
  #define DllFlags "ignoreversion"
#else
  #define AppGuid "{{6A1E4C9B-2F7D-4B83-9E15-8C3D0A7F5B21}"
  #define AppMutexName "Local\WebcamUsbApp"
  ; La version 1.0.x (Webcam USB) se instalaba con scripts en esta carpeta.
  #define OldDir "{commonpf}\WebcamUsb"
  #define DataDir "{commonappdata}\WebcamUsb"
  #define DllFlags "ignoreversion regserver restartreplace uninsrestartdelete"
#endif

[Setup]
AppId={#AppGuid}
AppName=EasyCam
AppVersion={#AppVersion}
AppVerName=EasyCam {#AppVersion}
VersionInfoVersion={#AppVersion}
VersionInfoProductName=EasyCam
OutputDir={#OutputDir}
OutputBaseFilename=EasyCam-Setup-{#AppVersion}
SetupIconFile=..\pc\app\app.ico
UninstallDisplayName=EasyCam
UninstallDisplayIcon={app}\EasyCam.exe
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
; La carpeta no se elige: los servicios de camara de Windows deben poder leer la DLL.
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableWelcomePage=no
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
MinVersion=10.0.22000
AppMutex={#AppMutexName}
#ifdef TestRoot
DefaultDirName={#TestRoot}\app
PrivilegesRequired=lowest
UsePreviousAppDir=no
#else
DefaultDirName={autopf}\EasyCam
PrivilegesRequired=admin
#endif

[Languages]
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#StageDir}\EasyCam.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\vcam.dll"; DestDir: "{app}"; Flags: {#DllFlags}
Source: "{#StageDir}\EasyCam.apk"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\NOTICE-vcam.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "phone-app.ps1"; DestDir: "{app}"; Flags: ignoreversion
; Solo se usa durante la instalacion.
Source: "get-adb.ps1"; Flags: dontcopy

#ifndef TestRoot
[Icons]
Name: "{autoprograms}\EasyCam"; Filename: "{app}\EasyCam.exe"; WorkingDir: "{app}"
Name: "{autodesktop}\EasyCam"; Filename: "{app}\EasyCam.exe"; WorkingDir: "{app}"; Tasks: desktopicon
#endif

[Run]
; Sin permisos de administrador: el programa no los necesita.
Filename: "{app}\EasyCam.exe"; Description: "Abrir EasyCam"; Flags: nowait postinstall skipifsilent runasoriginaluser

[UninstallDelete]
; adb no esta en [Files] porque se descarga al instalar.
Type: files; Name: "{app}\adb.exe"
Type: files; Name: "{app}\AdbWinApi.dll"
Type: files; Name: "{app}\AdbWinUsbApi.dll"
Type: files; Name: "{app}\NOTICE-platform-tools.txt"
Type: files; Name: "{#DataDir}\frames.bin"
Type: dirifempty; Name: "{#DataDir}"
Type: dirifempty; Name: "{app}"

[Code]
const
  TermsUrl = 'https://developer.android.com/studio/terms';
  ScriptHash = '{#GetSHA256OfFile(SourcePath + "get-adb.ps1")}';

var
  AdbPage: TInputOptionWizardPage;
  PhoneNote: String;

function HasAdb(Folder: String): Boolean;
begin
  Result := FileExists(Folder + '\adb.exe') and FileExists(Folder + '\AdbWinApi.dll')
    and FileExists(Folder + '\AdbWinUsbApi.dll');
end;

function TermsAccepted: Boolean;
begin
  Result := AdbPage.Values[0];
#ifdef TestRoot
  if ExpandConstant('{param:ACCEPTADB|0}') = '1' then Result := True;
#endif
end;

procedure OpenTerms(Sender: TObject);
var
  Code: Integer;
begin
  ShellExecAsOriginalUser('open', TermsUrl, '', '', SW_SHOWNORMAL, ewNoWait, Code);
end;

procedure InitializeWizard;
var
  Link: TNewStaticText;
begin
  AdbPage := CreateInputOptionPage(wpWelcome, 'Herramienta de Google (adb)',
    'EasyCam la usa para comunicarse con el celular por USB.',
    'Se descargará de Google durante la instalación (unos 8 MB). Antes debes aceptar sus condiciones.',
    False, False);
  AdbPage.Add('Acepto las condiciones del SDK de Android de Google');
  AdbPage.CheckListBox.Height := ScaleY(40);

  Link := TNewStaticText.Create(AdbPage);
  Link.Parent := AdbPage.Surface;
  Link.Caption := 'Leer las condiciones (developer.android.com/studio/terms)';
  Link.Cursor := crHand;
  Link.Font.Color := clBlue;
  Link.Font.Style := [fsUnderline];
  Link.Top := AdbPage.CheckListBox.Top + AdbPage.CheckListBox.Height + ScaleY(8);
  Link.OnClick := @OpenTerms;
end;

function ShouldSkipPage(PageID: Integer): Boolean;
begin
  Result := (PageID = AdbPage.ID) and HasAdb(WizardDirValue);
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  // En modo silencioso lo comprueba PrepareToInstall.
  if (CurPageID = AdbPage.ID) and not TermsAccepted and not WizardSilent then
  begin
    MsgBox('Para instalar EasyCam marca la casilla de las condiciones de Google.',
      mbInformation, MB_OK);
    Result := False;
  end;
end;

// Ejecuta un script de PowerShell; si falla, Detail explica por que.
function RunScript(Script, Arguments: String; var Detail: String): Boolean;
var
  Code, I: Integer;
  Quoted: String;
  Output: TExecOutput;
begin
  Detail := '';
  Quoted := Script;
  StringChangeEx(Quoted, '''', '''''', True);
  Result := ExecAndCaptureOutput(ExpandConstant('{sys}\WindowsPowerShell\v1.0\powershell.exe'),
    '-NoProfile -NonInteractive -ExecutionPolicy Bypass -Command "try { & ''' + Quoted + '''' +
    Arguments + ' } catch { [Console]::Error.WriteLine($_.Exception.Message); exit 1 }"',
    '', SW_HIDE, ewWaitUntilTerminated, Code, Output) and (Code = 0);
  if not Result then
    for I := 0 to GetArrayLength(Output.StdErr) - 1 do
    begin
      Log(Output.StdErr[I]);
      Detail := Detail + Output.StdErr[I] + #13#10;
    end;
end;

// Devuelve el motivo si no se pudo dejar adb en la carpeta del programa.
function DownloadAdb(App: String): String;
var
  Script, Arguments, Detail: String;
  Progress: TOutputProgressWizardPage;
  Done: Boolean;
begin
  Result := '';
  // El script se ejecuta desde la carpeta del programa, que solo un administrador puede
  // cambiar, y solo si es identico al que se empaqueto.
  ExtractTemporaryFile('get-adb.ps1');
  Script := App + '\get-adb.ps1';
  if not ForceDirectories(App) or
     not CopyFile(ExpandConstant('{tmp}\get-adb.ps1'), Script, False) then
  begin
    Result := 'No se pudo escribir en ' + App + '.';
    exit;
  end;
  if CompareText(GetSHA256OfFile(Script), ScriptHash) <> 0 then
  begin
    DeleteFile(Script);
    Result := 'El descargador de adb fue modificado y no se ejecuta.';
    exit;
  end;

  Arguments := ' -AcceptedTerms -Destination ''' + App + '''';
#ifdef AdbUrl
  Arguments := Arguments + ' -Url ''{#AdbUrl}''';
#endif
  Progress := CreateOutputProgressPage('Descargando adb',
    'Se descarga de Google y se comprueba su firma. Puede tardar un momento.');
  Progress.Show;
  try
    Done := RunScript(Script, Arguments, Detail);
  finally
    Progress.Hide;
  end;
  DeleteFile(Script);
  if not Done then
  begin
    RemoveDir(App);  // solo si quedo vacia
    Result := 'No se pudo preparar adb. Revisa la conexión a Internet y vuelve a ejecutar el instalador.'
      + #13#10#13#10 + Detail;
  end;
end;

function RemoveOldVersion: String;
var
  Script, Detail: String;
begin
  Result := '';
  Script := ExpandConstant('{#OldDir}\uninstall.ps1');
  if FileExists(Script) and not RunScript(Script, '', Detail) then
    Result := 'No se pudo quitar la versión anterior (Webcam USB). Cierra el programa, los navegadores '
      + 'y otras apps con cámara y vuelve a intentarlo.' + #13#10#13#10 + Detail;
end;

#ifndef TestRoot
procedure Run(Path, Params: String);
var
  Code: Integer;
begin
  Exec(Path, Params, '', SW_HIDE, ewWaitUntilTerminated, Code);
end;
#endif

// Un adb abierto bloquea sus archivos.
procedure CloseAdb;
begin
#ifndef TestRoot
  if FileExists(ExpandConstant('{app}\adb.exe')) then
    Run(ExpandConstant('{app}\adb.exe'), 'kill-server');
#endif
end;

// Los servicios de camara cargan la DLL; Windows los inicia de nuevo cuando hacen falta.
procedure StopCameraServices;
begin
#ifndef TestRoot
  Run(ExpandConstant('{sys}\net.exe'), 'stop FrameServerMonitor /y');
  Run(ExpandConstant('{sys}\net.exe'), 'stop FrameServer /y');
#endif
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  App: String;
begin
  Result := '';
  App := ExpandConstant('{app}');
  CloseAdb;
  // Primero adb: si falla, la version anterior queda como estaba.
  if not HasAdb(App) then
  begin
    if not TermsAccepted then
    begin
      Result := 'Falta adb. Para descargarlo hay que aceptar las condiciones de Google.';
      exit;
    end;
    Result := DownloadAdb(App);
    if Result <> '' then exit;
  end;
  Result := RemoveOldVersion;
  if Result <> '' then exit;
  StopCameraServices;
end;

// Una union o un enlace en lugar de la carpeta llevaria los permisos a otro sitio.
function IsLink(Path: String): Boolean;
var
  Found: TFindRec;
begin
  Result := False;
  if FindFirst(Path, Found) then
  begin
    Result := (Found.Attributes and $400) <> 0;  // FILE_ATTRIBUTE_REPARSE_POINT
    FindClose(Found);
  end;
end;

function Icacls(Path, Arguments: String): Boolean;
var
  Code: Integer;
begin
  Result := Exec(ExpandConstant('{sys}\icacls.exe'), '"' + Path + '" ' + Arguments + ' /Q',
    '', SW_HIDE, ewWaitUntilTerminated, Code) and (Code = 0);
end;

// Carpeta del video compartido. Cualquier usuario puede crear cosas en ProgramData, asi que
// nada de lo que ya exista ahi es de fiar. Al final los usuarios solo pueden leer y escribir
// frames.bin; sin crear ni borrar, no pueden convertir la carpeta en un enlace hacia
// archivos del sistema. Los servicios de camara y las apps solo leen.
function PrepareVideoFolder: Boolean;
var
  Folder, Frames, Guard: String;
begin
  Folder := ExpandConstant('{#DataDir}');
  Frames := Folder + '\frames.bin';
  Guard := Folder + '\instalando';
  if IsLink(Folder) then RemoveDir(Folder);  // borra el enlace, no su destino
  Result := not IsLink(Folder) and ForceDirectories(Folder);
  if not Result then exit;
  // /L en las ordenes sobre la carpeta: si fuera un enlace, no se toca su destino.
#ifndef TestRoot
  Result := Icacls(Folder, '/setowner *S-1-5-32-544 /L');
  if not Result then exit;
#endif
  // Una carpeta con algo dentro no se puede convertir en enlace mientras se prepara.
  SaveStringToFile(Guard, '', False);
  Result := Icacls(Folder, '/reset /L');  // quita permisos puestos antes por cualquiera
  if Result then
  begin
    if IsLink(Frames) then RemoveDir(Frames);
    DeleteFile(Frames);  // si era un enlace a otro archivo, solo se borra el enlace
    Result := not IsLink(Frames) and not FileExists(Frames)
      and SaveStringToFile(Frames, '', False);
  end;
  DeleteFile(Guard);
  Result := Result
    and Icacls(Folder, '/inheritance:r /grant *S-1-5-18:(OI)(CI)F *S-1-5-32-544:(OI)(CI)F '
      + '*S-1-5-19:(OI)(CI)R *S-1-15-2-1:(OI)(CI)R *S-1-5-32-545:(RX) '
      + '*S-1-5-32-545:(OI)(IO)(R,W) /L')
    // Sin /L: con /L el archivo copia los permisos como "solo para heredar" y nadie
    // podria escribirlo.
    and Icacls(Frames, '/reset')
    and not IsLink(Folder);
end;

#ifndef TestRoot
procedure InstallPhoneApp;
var
  Code: Integer;
begin
  WizardForm.StatusLabel.Caption := 'Instalando la app en el celular. Si allí aparece un aviso, acéptalo.';
  // El script no espera para siempre y cierra el adb que abre como administrador.
  if not Exec(ExpandConstant('{sys}\WindowsPowerShell\v1.0\powershell.exe'),
      ExpandConstant('-NoProfile -NonInteractive -ExecutionPolicy Bypass -File "{app}\phone-app.ps1" '
        + '-Adb "{app}\adb.exe" -Apk "{app}\EasyCam.apk"'),
      '', SW_HIDE, ewWaitUntilTerminated, Code) then
    Code := 3;
  case Code of
    0: PhoneNote := 'La app EasyCam quedó instalada en el celular.';
    2: PhoneNote := 'No se encontró un celular autorizado. Para instalar la app, conéctalo con la '
         + 'depuración USB, acepta el aviso en su pantalla y vuelve a ejecutar este instalador, '
         + 'o instala el APK de EasyCam en el celular.';
    4: PhoneNote := 'El celular no respondió a tiempo. Mira si muestra un aviso y vuelve a ejecutar '
         + 'este instalador, o instala el APK de EasyCam en el celular.';
  else
    PhoneNote := 'No se pudo instalar la app en el celular. Desinstala allí la versión anterior '
      + 'y vuelve a ejecutar este instalador, o instala el APK de EasyCam.';
  end;
end;
#endif

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then
  begin
    if not PrepareVideoFolder then
      SuppressibleMsgBox('No se pudo preparar ' + ExpandConstant('{#DataDir}') +
        '. La cámara puede no mostrar imagen: vuelve a ejecutar el instalador.',
        mbError, MB_OK, IDOK);
#ifndef TestRoot
    InstallPhoneApp;
#endif
  end;
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if (CurPageID = wpFinished) and (PhoneNote <> '') then
  begin
    WizardForm.FinishedLabel.Caption := WizardForm.FinishedLabel.Caption + #13#10#13#10 + PhoneNote;
    WizardForm.FinishedLabel.AdjustHeight;
    WizardForm.RunList.Top := WizardForm.FinishedLabel.Top + WizardForm.FinishedLabel.Height
      + ScaleY(12);
  end;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then
  begin
    CloseAdb;
    StopCameraServices;
  end;
end;
