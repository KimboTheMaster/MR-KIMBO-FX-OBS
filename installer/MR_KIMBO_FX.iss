; MR. KIMBO FX — instalador Windows sin firma digital
#define ArtifactVersion StringChange(PluginVersion, ".", "_")
[Setup]
AppId={{42D0F718-431D-4E2F-889F-62F1F96D43C9}
AppName=MR. KIMBO FX
AppVersion={#PluginVersion}
VersionInfoVersion={#PluginVersion}
AppPublisher=MR. KIMBO
AppMutex=OBSStudioCore
DefaultDirName={commonappdata}\obs-studio\plugins\mr-kimbo-fx
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
OutputDir=..\installer-output
OutputBaseFilename=MR_KIMBO_FX_{#ArtifactVersion}_SETUP
Compression=lzma
SolidCompression=yes
WizardStyle=modern
SetupLogging=yes
Uninstallable=yes
[Files]
Source: "{#PackagePluginDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
[Code]
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  OldDir, BackupDir, Params: String;
  ResultCode: Integer;
begin
  Result := '';
  OldDir := ExpandConstant('{commonappdata}\obs-studio\plugins\mr-kimbo-fx');
  if DirExists(OldDir) then
  begin
    BackupDir := ExpandConstant('{commonappdata}\MR-KIMBO-FX-Backups\') +
      GetDateTimeString('yyyymmdd-hhnnss', #0, #0);
    if not ForceDirectories(BackupDir) then
    begin
      Result := 'No se pudo crear la carpeta de respaldo. Instalacion cancelada.';
      Exit;
    end;
    Params := '"' + OldDir + '" "' + BackupDir + '" /E /R:1 /W:1';
    if not Exec(ExpandConstant('{sys}\robocopy.exe'), Params, '', SW_HIDE, ewWaitUntilTerminated, ResultCode) then
    begin
      Result := 'No se pudo iniciar el respaldo. Instalacion cancelada.';
      Exit;
    end;
    if ResultCode > 7 then
      Result := 'Error al respaldar el plugin anterior. Instalacion cancelada.';
  end;
end;
