# Installs, updates or removes the EU4 Community Patch on Windows (Steam and GOG). In PowerShell:
#
#   irm https://raw.githubusercontent.com/Togtja/eu4_community_patch/main/install.ps1 | iex
#
# It shows what is installed and asks what to do. With an action it asks nothing (a piped script takes no options):
#   & ([scriptblock]::Create((irm https://raw.githubusercontent.com/Togtja/eu4_community_patch/main/install.ps1))) -Update
#
#   -Install, -Update  install the newest version, or replace an older one with it
#   -Uninstall         remove the patch (your settings in the game's user folder stay)
#   -Status            only say what is installed where
#   -Game DIR          the game's folder, if it is not found by itself
#   -Version X         that version instead of the newest
#   -From DIR          take the release files from DIR instead of GitHub (testing)
#   -Yes               with several copies of the game: all of them, without asking
#
# It adds version.dll and two more files beside eu4.exe and changes none of the game's own files.
param(
    [switch]$Install,
    [switch]$Update,
    [switch]$Uninstall,
    [switch]$Status,
    [string]$Game,
    [string]$Version,
    [string]$From,
    [switch]$Yes
)

# In a function called on the last line, so a download cut off half way does nothing. Errors are thrown, never "exit":
# run with iex, that would close the player's window.
function Invoke-Eu4cpInstaller {
    param([switch]$Install, [switch]$Uninstall, [switch]$Status, [string]$Game, [string]$Version, [string]$From, [switch]$Yes)
    $ErrorActionPreference = 'Stop'
    $ProgressPreference = 'SilentlyContinue' # Windows PowerShell's progress bar makes downloads many times slower
    [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
    $repo = 'Togtja/eu4_community_patch'
    $package = 'eu4cp-windows-x86_64.zip'
    $files = 'eu4cp_localisation', 'eu4cp_version.txt', 'version.dll' # the DLL last: from then on the game loads it

    function Find-Games {
        $found = @()
        $steam = (Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath
        if ($steam -and (Test-Path -LiteralPath "$steam/steamapps/libraryfolders.vdf")) {
            $libraries = @($steam)
            foreach ($line in Get-Content -LiteralPath "$steam/steamapps/libraryfolders.vdf" -Encoding UTF8) {
                if ($line -match '^\s*"path"\s*"(.*)"\s*$') { $libraries += $Matches[1] -replace '\\\\', '\' }
            }
            foreach ($library in $libraries) {
                $manifest = "$library/steamapps/appmanifest_236850.acf"
                if (-not (Test-Path -LiteralPath $manifest)) { continue }
                foreach ($line in Get-Content -LiteralPath $manifest -Encoding UTF8) {
                    if ($line -match '^\s*"installdir"\s*"(.*)"\s*$') { $found += "$library/steamapps/common/$($Matches[1])" }
                }
            }
        }
        foreach ($key in 'HKLM:\SOFTWARE\WOW6432Node\GOG.com\Games', 'HKLM:\SOFTWARE\GOG.com\Games') {
            foreach ($entry in Get-ChildItem $key -ErrorAction SilentlyContinue) {
                $gog = Get-ItemProperty $entry.PSPath
                if ($gog.gameName -like 'Europa Universalis IV*' -and $gog.path) { $found += $gog.path }
            }
        }
        # One folder can be listed twice (as C:/x and c:\x); a DLC entry of GOG names the game's own folder.
        $found | Where-Object { Test-Path -LiteralPath (Join-Path $_ 'eu4.exe') } |
            ForEach-Object { (Get-Item -LiteralPath $_).FullName } | Sort-Object -Unique
    }

    # A DLL of ours, of any version: another mod's version.dll is never replaced or removed.
    function Test-Ours([string]$dll) {
        [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($dll)).Contains('EU4 Community Patch')
    }

    function Get-ReleaseFile([string]$name, [string]$to) {
        if ($From) { Copy-Item -LiteralPath (Join-Path $From $name) $to; return }
        $base = "https://github.com/$repo/releases/latest/download"
        if ($Version) { $base = "https://github.com/$repo/releases/download/v$($Version -replace '^v', '')" }
        try { Invoke-WebRequest "$base/$name" -OutFile $to -UseBasicParsing }
        catch { throw "Could not download $base/$name ($($_.Exception.Message))" }
    }

    function Get-NewestVersion { # empty if it cannot be found out
        if ($Version) { return $Version -replace '^v', '' }
        if ($From) { return '' }
        # .../releases/latest leads to .../releases/tag/v1.2.3
        try {
            $request = [Net.WebRequest]::Create("https://github.com/$repo/releases/latest")
            $request.Method = 'HEAD'; $request.Timeout = 10000
            $response = $request.GetResponse()
            $url = $response.ResponseUri.AbsoluteUri; $response.Close()
            if ($url -match '/releases/tag/v(.+)$') { return $Matches[1] }
        }
        catch { Write-Verbose "newest version: $($_.Exception.Message)" }
        ''
    }

    function Get-InstalledVersion([string]$dir) { # empty if the patch is not there
        $dll = Join-Path $dir 'version.dll'; $file = Join-Path $dir 'eu4cp_version.txt'
        if (-not (Test-Path -LiteralPath $dll) -or -not (Test-Ours $dll)) { return '' }
        if (Test-Path -LiteralPath $file) { (Get-Content -LiteralPath $file -TotalCount 1) } else { 'unknown' }
    }

    # Returns install, uninstall or quit.
    function Show-Menu([string[]]$games) {
        Write-Host "EU4 Community Patch`n"
        foreach ($dir in $games) { Show-Status $dir }
        $installed = @($games | ForEach-Object { Get-InstalledVersion $_ } | Where-Object { $_ } | Sort-Object -Unique)
        $newest = Get-NewestVersion
        $what = if ($installed.Count -eq 0) { 'Install' + $(if ($newest) { " version $newest" }) }
        elseif ($newest -and $installed.Count -eq 1 -and $installed[0] -eq $newest) { "Install version $newest again (it is the newest)" }
        else { 'Update' + $(if ($newest) { " to version $newest" }) }
        Write-Host "`n  1) $what"
        if ($installed.Count) { Write-Host '  2) Uninstall' }
        Write-Host '  q) Quit'
        while ($true) {
            $answer = Read-Host 'Choose [1]'
            if ($answer -eq '' -or $answer -eq '1') { return 'install' }
            if ($answer -eq '2' -and $installed.Count) { return 'uninstall' }
            if ($answer -match '^[qQ]') { return 'quit' }
        }
    }

    function Show-Status([string]$dir) {
        $dll = Join-Path $dir 'version.dll'
        if (-not (Test-Path -LiteralPath $dll)) { Write-Host "${dir}: not installed" }
        elseif (-not (Test-Ours $dll)) { Write-Host "${dir}: not installed (version.dll is another mod's)" }
        else {
            Write-Host "${dir}: version $(Get-InstalledVersion $dir), installed"
        }
    }

    if ($Game) {
        if (-not (Test-Path -LiteralPath (Join-Path $Game 'eu4.exe'))) { throw "There is no eu4.exe in $Game" }
        $games = @((Get-Item -LiteralPath $Game).FullName)
    }
    else { $games = @(Find-Games) }
    if ($games.Count -eq 0) { throw 'Europa Universalis IV was not found. Say where it is with -Game "C:\...\Europa Universalis IV"' }
    if ($Status) { foreach ($dir in $games) { Show-Status $dir }; return }
    # Without a console to ask in (a script), no action means install.
    if (-not ($Install -or $Uninstall) -and [Environment]::UserInteractive -and -not [Console]::IsInputRedirected) {
        $choice = Show-Menu $games
        if ($choice -eq 'quit') { return }
        $Uninstall = $choice -eq 'uninstall'
    }
    if (Get-Process eu4 -ErrorAction SilentlyContinue) { throw 'Close the game first.' }

    $temp = Join-Path ([IO.Path]::GetTempPath()) "eu4cp-$([guid]::NewGuid())"
    New-Item -ItemType Directory $temp | Out-Null
    try {
        if (-not $Uninstall) {
            Get-ReleaseFile 'SHA256SUMS' "$temp/SHA256SUMS"
            Get-ReleaseFile $package "$temp/$package"
            $hash = (Get-FileHash -Algorithm SHA256 -LiteralPath "$temp/$package").Hash
            if (-not (Select-String -LiteralPath "$temp/SHA256SUMS" -SimpleMatch "$hash  $package" -Quiet)) {
                throw "$package is damaged (its checksum is wrong); try again"
            }
            Expand-Archive -LiteralPath "$temp/$package" -DestinationPath "$temp/files"
        }
        $changed = $false
        foreach ($dir in $games) {
            $what = if ($Uninstall) { 'Uninstall from' } else { 'Install into' }
            if ($games.Count -gt 1 -and -not $Yes -and (Read-Host "$what $dir? [Y/n]") -match '^[nN]') { continue }
            $dll = Join-Path $dir 'version.dll'
            if ((Test-Path -LiteralPath $dll) -and -not (Test-Ours $dll)) {
                Write-Warning "$dir has another mod's version.dll; it was left alone and nothing was changed there."
                continue
            }
            try {
                if (-not $Uninstall) {
                    $build = (Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $dir 'eu4.exe')).Hash
                    if (-not (Select-String -LiteralPath "$temp/files/known_builds.txt" -SimpleMatch "windows $build " -Quiet)) {
                        Write-Warning 'This version of the game is not one the patch knows, so the patch will switch itself off in it.'
                    }
                }
                # What an update from inside the game replaced; the next start of the game would delete it.
                Remove-Item -LiteralPath (Join-Path $dir 'version.dll.eu4cp-old') -Force -ErrorAction SilentlyContinue
                foreach ($name in $files) {
                    $target = Join-Path $dir $name
                    if (Test-Path -LiteralPath $target) { Remove-Item -LiteralPath $target -Recurse -Force }
                    if (-not $Uninstall) { Copy-Item -LiteralPath "$temp/files/$name" $target -Recurse }
                }
            }
            catch [UnauthorizedAccessException] {
                throw "Windows does not allow writing to $dir. Open PowerShell with `"Run as administrator`" and try again."
            }
            $changed = $true
            if ($Uninstall) { Write-Host "Removed from $dir" } else { Show-Status $dir }
        }
        if ($changed -and $Uninstall) {
            Write-Host "Done. Your settings and log stay in Documents\Paradox Interactive\Europa Universalis IV\eu4cp."
        }
        elseif ($changed) {
            Write-Host 'Done. Start the game as usual; the patch''s settings are under Settings, Game, "Community Patch".'
        }
    }
    finally { Remove-Item -LiteralPath $temp -Recurse -Force -ErrorAction SilentlyContinue }
}

try {
    Invoke-Eu4cpInstaller -Install:($Install -or $Update) -Uninstall:$Uninstall -Status:$Status -Game $Game -Version $Version -From $From -Yes:$Yes
}
catch { Write-Host "Error: $($_.Exception.Message)" -ForegroundColor Red } # not PowerShell's five lines of source
