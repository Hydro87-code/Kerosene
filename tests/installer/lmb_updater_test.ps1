# release/update-larp-more-better.bat on made-up folders (Windows only; build-pc.yml runs it). -Stage: the put-together update folder.
param([Parameter(Mandatory)][string]$Stage)
$ErrorActionPreference = 'Stop'
$script:bad = 0
function Check($ok, $what) { if ($ok) { "  PASS  $what" } else { "  FAIL  $what"; $script:bad++ } }
function Put($path, $text) { New-Item -ItemType Directory -Force (Split-Path $path) | Out-Null; [IO.File]::WriteAllText($path, $text) }
function Sha($f) { (Get-FileHash $f).Hash }
$here = Join-Path $env:RUNNER_TEMP 'lmb test'
$t = "$here\larp more better"
Put "$t\bin\larp.exe" 'x'; Put "$t\mods\Kerosene.asi" 'old'; Put "$t\mods\Kerosene\settings.ini" 'menu_key=F2'
[IO.File]::WriteAllBytes("$t\mods\ViceHook.dll", [Text.Encoding]::Unicode.GetBytes('old ViceHook'))
New-Item -ItemType Directory -Force "$here\local", "$here\user" | Out-Null
$env:LOCALAPPDATA = "$here\local"; $env:USERPROFILE = "$here\user"
Put "$here\typed.txt" "$t`r`n`r`n`r`n`r`n"
$out = (cmd /c "`"$Stage\update-larp-more-better.bat`" < `"$here\typed.txt`"" 2>&1 | Out-String)
$code = $LASTEXITCODE
Check ($code -eq 0 -and (Sha "$t\mods\Kerosene.asi") -eq (Sha "$Stage\Kerosene.asi")) 'Kerosene is updated'
Check ((Sha "$t\mods\ViceHook.dll") -eq (Sha "$Stage\vicehook\ViceHook.dll")) 'ViceHook is updated'
Check ((Get-Item "$t\Kerosene-backup\ViceHook.dll").Length -eq 24) 'the old ViceHook is kept'
Check (-not (Test-Path "$t\xinput1_4.dll") -and -not (Test-Path "$t\bin\xinput1_4.dll")) 'no loader is added'
Check ((Get-Content -Raw "$t\mods\Kerosene\settings.ini") -eq 'menu_key=F2') 'settings as they were'
if ($bad) { $out; exit 1 }
'all good'
exit 0
