# Tests install.ps1 on real Windows, in run.sh's VM. C:\eu4cp has install.ps1, eu4.exe (GOG's) and the packages old\
# and new\. Steam is only its registry entry and library files here, with a folder name that needs care. GOG's entry is
# the real one if its game was installed (run.sh --gog), else one like it.
$ErrorActionPreference = 'Stop'
$here = 'C:\eu4cp'
$script:failed = 0
function Ok([string]$name, $expected, $got) {
    if ("$expected" -ceq "$got") { Write-Output "ok   $name" }
    else { Write-Output "FAIL $name (expected '$expected', got '$got')"; $script:failed = 1 }
}
# As a player runs it: a process of its own, its whole output as text. $answers are typed into its questions.
function Run([string]$options, [string]$answers = '') {
    [IO.File]::WriteAllText("$here\answers.txt", $answers)
    $ErrorActionPreference = 'Continue'
    (cmd /c "powershell -NoProfile -ExecutionPolicy Bypass -File $here\install.ps1 $options < $here\answers.txt 2>&1" | Out-String).Trim()
}
function Names([string]$dir) { ((Get-ChildItem -LiteralPath $dir -Force | Sort-Object Name).Name) -join ' ' }
function Has([string]$text, [string]$part) { $text.Contains($part) }
function VersionIn([string]$dir) { if (Test-Path -LiteralPath "$dir\eu4cp_version.txt") { Get-Content -LiteralPath "$dir\eu4cp_version.txt" } else { 'none' } }

# --- Steam with a second library, GOG ---
$steam = 'C:\Program Files (x86)\Steam'
$library = "C:\Sp$([char]0xE9)l [x] & it's" # an accent, brackets, an ampersand and a quote
$steamGame = "$library\steamapps\common\Europa Universalis IV"
Remove-Item -LiteralPath $library -Recurse -Force -ErrorAction SilentlyContinue
[void][IO.Directory]::CreateDirectory("$steam\steamapps")
[void][IO.Directory]::CreateDirectory($steamGame)
Copy-Item "$here\eu4.exe" -Destination "$here\copy.exe"; Move-Item -LiteralPath "$here\copy.exe" -Destination "$steamGame\eu4.exe"
if (-not (Test-Path 'HKCU:\Software\Valve\Steam')) { New-Item 'HKCU:\Software\Valve\Steam' -Force | Out-Null }
Set-ItemProperty 'HKCU:\Software\Valve\Steam' SteamPath 'c:/program files (x86)/steam'
$vdf = "`"libraryfolders`"`n{`n`t`"0`"`n`t{`n`t`t`"path`"`t`t`"$($steam -replace '\\', '\\')`"`n`t}`n`t`"1`"`n`t{`n`t`t`"path`"`t`t`"$($library -replace '\\', '\\')`"`n`t}`n}`n"
$utf8 = New-Object Text.UTF8Encoding $false # as Steam writes it
[IO.File]::WriteAllText("$steam\steamapps\libraryfolders.vdf", $vdf, $utf8)
[IO.File]::WriteAllText("$library\steamapps\appmanifest_236850.acf", "`"AppState`"`n{`n`t`"appid`"`t`t`"236850`"`n`t`"installdir`"`t`t`"Europa Universalis IV`"`n}`n", $utf8)

$gogKey = 'HKLM:\SOFTWARE\WOW6432Node\GOG.com\Games'
$gog = Get-ChildItem $gogKey -ErrorAction SilentlyContinue | Get-ItemProperty | Where-Object { $_.gameName -like 'Europa Universalis IV*' } | Select-Object -First 1
if ($gog) { Write-Output "GOG's own entry: '$($gog.gameName)' in $($gog.path)"; $gogGame = $gog.path.TrimEnd('\') }
else {
    $gogGame = 'C:\GOG Games\Europa Universalis IV'
    [void][IO.Directory]::CreateDirectory($gogGame); Copy-Item "$here\eu4.exe" $gogGame
    New-Item "$gogKey\1" -Force | Out-Null
    Set-ItemProperty "$gogKey\1" gameName 'Europa Universalis IV'; Set-ItemProperty "$gogKey\1" path $gogGame
}
$steamBefore = Names $steamGame; $gogBefore = Names $gogGame

# --- The tests ---
$out = Run '-Status'
Ok 'finds the game in a second Steam library' $true (Has $out "${steamGame}: not installed")
Ok 'finds the GOG game' $true (Has $out "${gogGame}: not installed")

# Read-Host prints no question when its input is redirected: this one does, and answers no.
$out = (powershell -NoProfile -Command "function Read-Host([string]`$question) { [Console]::WriteLine(`$question); 'n' }; & ([scriptblock]::Create((Get-Content -Raw $here\install.ps1))) -Install -From $here\old" 2>&1 | Out-String)
Ok 'asks about each copy by its folder' $true ((Has $out "Install into ${gogGame}? [Y/n]") -and (Has $out "Install into ${steamGame}? [Y/n]"))
$out = Run "-Install -From $here\old" "n`r`ny`r`n"
Ok 'no: not installed there' 'none' (VersionIn $gogGame)
Ok 'yes: installed there' '0.1.0' (VersionIn $steamGame)
Ok 'knows this build of the game' $false (Has $out 'not one the patch knows')

$out = Run "-Update -Yes -From $here\new"
Ok 'an update with -Yes asks nothing' $false (Has $out '[Y/n]')
Ok 'it updates one and installs the other' '0.2.0 0.2.0' "$(VersionIn $steamGame) $(VersionIn $gogGame)"
Ok 'the DLL is the package''s' (Get-FileHash "$here\new\files\version.dll").Hash (Get-FileHash -LiteralPath "$steamGame\version.dll").Hash
Ok 'with the translations' $true (Test-Path -LiteralPath "$steamGame\eu4cp_localisation\eu4cp_l_english.yml")
Ok '-Status names the version' $true (Has (Run '-Status') "${steamGame}: version 0.2.0, installed")

Copy-Item "$env:SystemRoot\System32\PING.EXE" "$here\run\eu4.exe" -Force
$running = Start-Process "$here\run\eu4.exe" '-t 127.0.0.1' -PassThru -WindowStyle Hidden
$out = Run '-Uninstall -Yes'
Stop-Process $running; $running.WaitForExit()
Ok 'nothing while the game runs' $true ((Has $out 'Close the game first') -and (VersionIn $steamGame) -eq '0.2.0')

[IO.File]::WriteAllText("$steamGame\version.dll.eu4cp-old", 'x')
$out = Run '-Uninstall -Yes'
Ok 'uninstall leaves the Steam folder as it was' $steamBefore (Names $steamGame)
Ok 'and the GOG folder' $gogBefore (Names $gogGame)

[IO.File]::WriteAllText("$gogGame\version.dll", 'another mod')
$out = Run "-Install -From $here\new -Game `"$gogGame`""
Ok 'another mod''s version.dll is left alone' 'another mod' ([IO.File]::ReadAllText("$gogGame\version.dll"))
Remove-Item -LiteralPath "$gogGame\version.dll"

Copy-Item "$here\new" "$here\bad" -Recurse -Force; [IO.File]::AppendAllText("$here\bad\eu4cp-windows-x86_64.zip", 'x')
$out = Run "-Install -Yes -From $here\bad"
Ok 'a damaged package is not installed' $true ((Has $out 'is damaged') -and (VersionIn $steamGame) -eq 'none')

# As the README's one-liners run it: from text, without a file.
$ErrorActionPreference = 'Continue'
$out = (powershell -NoProfile -Command "& ([scriptblock]::Create((Get-Content -Raw $here\install.ps1))) -Status; 'still here'" 2>&1 | Out-String)
Ok 'the one-liner with an option works' $true ((Has $out $steamGame) -and (Has $out 'still here'))
$out = ('q' | powershell -NoProfile -Command "Get-Content -Raw $here\install.ps1 | iex; 'still here'" 2>&1 | Out-String)
Ok 'the one-liner without options does not close the window' $true (Has $out 'still here')
Write-Output "(it said: $(($out -split "`r?`n" | Where-Object { $_ }) -join ' / '))"
exit $script:failed
