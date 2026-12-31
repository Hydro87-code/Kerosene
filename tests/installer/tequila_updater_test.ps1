# release/update-tequila.bat on made-up folders (Windows only; build-pc.yml runs it). -Stage: the put-together update folder.
param([Parameter(Mandatory)][string]$Stage)
$ErrorActionPreference = 'Stop'
$script:bad = 0
function Check($ok, $what) { if ($ok) { "  PASS  $what" } else { "  FAIL  $what"; $script:bad++ } }
$base = Join-Path $env:RUNNER_TEMP 'teq test (1)'
$n = 0
function Run($typed) {
    $in = Join-Path $here 'typed.txt'
    [IO.File]::WriteAllText($in, ($typed -join "`r`n") + "`r`n")
    $env:LOCALAPPDATA = "$here\local"; $env:USERPROFILE = "$here\user"
    $bat = Join-Path $Stage 'update-tequila.bat'
    $script:out = (cmd /c "`"$bat`" < `"$in`"" 2>&1 | Out-String)
    $script:code = $LASTEXITCODE
}
function Fresh { $script:n++; $script:here = "$base\$n"; New-Item -ItemType Directory -Force "$here\local\Kerosene", "$here\user\Desktop" | Out-Null }
function Put($path, $text) { New-Item -ItemType Directory -Force (Split-Path $path) | Out-Null; [IO.File]::WriteAllText($path, $text) }
$asi = (Get-FileHash "$Stage\Kerosene.asi").Hash
$sha = { param($f) (Get-FileHash $f).Hash }
$vh = & $sha "$Stage\vicehook\ViceHook.dll"; $ld = & $sha "$Stage\vicehook\xinput1_4.dll"
$wide = { param($path, $text) New-Item -ItemType Directory -Force (Split-Path $path) | Out-Null; [IO.File]::WriteAllBytes($path, [Text.Encoding]::Unicode.GetBytes($text)) }
$isNew = { param($t) (Get-FileHash "$t\mods\Kerosene.asi").Hash -eq $asi -and (Select-String -Quiet '^Military\|' "$t\mods\Kerosene\vehicles.txt") }

'== an install there already, found on the Desktop'
Fresh; $t = "$here\user\Desktop\My Tequila (2)\Tequila"
Put "$t\tequila.exe" 'x'; & $wide "$t\xinput1_4.dll" 'old ViceHook loader'; & $wide "$t\mods\ViceHook.dll" 'old ViceHook'; Put "$t\mods\Kerosene.asi" 'old'
Put "$t\mods\Kerosene\settings.ini" 'menu_key=F2'; Put "$t\mods\Kerosene\vehicles.txt" 'mine'; Put "$t\mods\Kerosene\outfits\a.txt" 'o'
Run @('', '', '')
Check ($code -eq 0 -and (& $isNew $t)) 'the new files are in'
Check ((Get-Content -Raw "$t\mods\Kerosene\settings.ini") -eq 'menu_key=F2' -and (Test-Path "$t\mods\Kerosene\outfits\a.txt")) 'settings and saved things as they were'
$b = "$t\Kerosene-backup\before-update"
Check ((Get-Content -Raw "$b\Kerosene.asi") -eq 'old' -and (Get-Content -Raw "$b\Kerosene\vehicles.txt") -eq 'mine') 'the old version is kept'
Check ((& $sha "$t\mods\ViceHook.dll") -eq $vh -and (& $sha "$t\xinput1_4.dll") -eq $ld) 'an older ViceHook and its loader are brought up to date'
Check ((Get-Item "$b\ViceHook.dll").Length -eq 24 -and (Get-Item "$b\xinput1_4.dll").Length -eq 38) 'and the old ones are kept'
Check ((Get-Content "$here\local\Kerosene\installer-tequila-folder.txt") -eq "`"$t`"") 'the folder is remembered'
if ($bad) { $out }

'== a new one in LOCALAPPDATA, settings from larp-more-better'
Fresh; $t = "$here\local\tequila"; $l = "$here\larp more (better)"
Put "$t\tequila.exe" 'x'; Put "$l\mods\Kerosene\settings.ini" 'menu_key=F3'; Put "$l\mods\Kerosene\vehicles.txt" 'mine'
Put "$here\local\Kerosene\installer-larp-folder.txt" "`"$l`"`r`n"
Run @('', '', '')
Check ($code -eq 0 -and (& $isNew $t)) 'the new files are in, also over a list brought along'
Check ((Get-Content -Raw "$t\mods\Kerosene\settings.ini") -eq 'menu_key=F3') 'the settings came over'
Check ((Get-Content -Raw "$l\mods\Kerosene\vehicles.txt") -eq 'mine') 'larp-more-better as it was'
Check ((& $sha "$t\mods\ViceHook.dll") -eq $vh -and (& $sha "$t\xinput1_4.dll") -eq $ld) 'ViceHook and its loader are in: nothing else to install'
Run @('', '', '')
Check ($code -eq 0 -and $out -notmatch 'has no settings') 'a second run asks for nothing more'
$t2 = "$here\else"; Put "$t2\tequila.exe" 'x'
Run @('C', "`"$t2\tequila.exe`"", '', 'N', '')
Check ($code -eq 0 -and (& $isNew $t2) -and -not (Test-Path "$t2\mods\Kerosene\settings.ini")) 'another folder by its tequila.exe, without the settings'
if ($bad) { $out }

'== files that are not ViceHook's own'
Fresh; $t = "$here\local\tequila"; Put "$t\tequila.exe" 'x'; Put "$t\xinput1_4.dll" 'another mod'; Put "$t\mods\ViceHook.dll" "V`0i`0c`0e`0H`0o`0o`0k`0 vise_compat_vicehook_init"
Run @('', '', '')
Check ($code -eq 0 -and (Get-Content -Raw "$t\xinput1_4.dll") -eq 'another mod' -and (Get-Item "$t\mods\ViceHook.dll").Length -eq 42) "another mod's and VISE's stay"
Check ((& $isNew $t) -and ([regex]::Matches($out, "isn't ViceHook's own").Count -eq 2)) 'the new files are in, and it says so'
if ($bad) { $out }

'== a newer ViceHook'
Fresh; $t = "$here\local\tequila"; Put "$t\tequila.exe" 'x'; New-Item -ItemType Directory -Force "$t\mods" | Out-Null
$cs = '[assembly: System.Reflection.AssemblyInformationalVersion("99.1.0")] [assembly: System.Reflection.AssemblyProduct("ViceHook")] public class X {}'
Put "$here\x.cs" $cs; & "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:library "/out:$t\mods\ViceHook.dll" "$here\x.cs" | Out-Null
$was = & $sha "$t\mods\ViceHook.dll"
Run @('', '', '')
Check ($code -eq 0 -and (& $sha "$t\mods\ViceHook.dll") -eq $was -and $out -match 'yours is newer') 'it stays'
if ($bad) { $out }

'== none'
Fresh
Run @("$here\user", '', '')
Check ($code -eq 1 -and $out -match 'no tequila.exe there' -and $out -match 'Nothing was changed') 'a wrong folder is refused, and Enter stops'
if ($bad) { $out; exit 1 }
'all good'
exit 0  # not the last run's code: that one was meant to stop
