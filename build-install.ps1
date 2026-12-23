<#
Pulls the current branch, builds the game (x86 MSVC, Ninja, Jolt ragdolls on) and installs it
into the separate test copy. Folders come from local-paths.cfg (see local-paths.example.cfg).

  powershell -ExecutionPolicy Bypass -File build-install.ps1
    -NoPull      build what is checked out
    -NoInstall   stop after the build
    -All         also install scripts.dll, BandTest.dll and the launchers (default: Renegade.exe/.pdb)
    -Vr          also build and install RenegadeVR.dll and openxr_loader.dll

Replaced files are backed up in the test copy as Backup-install-<date>. Settings (.ini) and Data
are never touched. The game is not started.
#>
param([switch]$NoPull, [switch]$NoInstall, [switch]$All, [switch]$Vr)
$ErrorActionPreference = 'Stop'
$repo = $PSScriptRoot

function Invoke-Checked([string]$What, [scriptblock]$Command) {
    & $Command
    if ($LASTEXITCODE -ne 0) { throw "$What failed (exit code $LASTEXITCODE)." }
}

# --- this PC's folders ---
$configFile = Join-Path $repo 'local-paths.cfg'
if (-not (Test-Path -LiteralPath $configFile)) {
    throw 'local-paths.cfg not found. Copy local-paths.example.cfg to local-paths.cfg and fill it in.'
}
$cfg = @{}
foreach ($line in Get-Content -LiteralPath $configFile) {
    if ($line -match '^\s*([A-Z_]+)\s*=\s*(.*?)\s*$') { $cfg[$Matches[1]] = $Matches[2] }
}
$needed = @('VCVARSALL', 'DLLTOOL', 'BUILD_DIR')
if (-not $NoInstall) { $needed += 'TEST_DIR' }
if ($Vr) { $needed += 'VR_BUILD_DIR' }
foreach ($key in $needed) { if (-not $cfg[$key]) { throw "$key is not set in local-paths.cfg." } }
if (-not $NoInstall -and -not (Test-Path -LiteralPath (Join-Path $cfg.TEST_DIR 'Renegade.exe'))) {
    throw 'TEST_DIR in local-paths.cfg has no Renegade.exe.'
}

# --- pull ---
if (-not $NoPull) {
    Invoke-Checked 'git pull' { git -C $repo pull --ff-only }
}
$commit = git -C $repo rev-parse --short HEAD
$branch = git -C $repo rev-parse --abbrev-ref HEAD
Write-Host "Building $branch $commit"
if (-not (Test-Path -LiteralPath (Join-Path $repo 'Code\VoxelGore\gore\lowpoly_skeleton_data.inc'))) {
    Write-Warning 'lowpoly_skeleton_data.inc is missing: this build will have the old simple bones.'
}

# --- compiler environment ---
$vars = & cmd.exe /d /c "call `"$($cfg.VCVARSALL)`" x86 >nul && set"
if ($LASTEXITCODE -ne 0) { throw 'vcvarsall.bat failed.' }
foreach ($line in $vars) {
    if ($line -match '^([^=]+)=(.*)$') { Set-Item -LiteralPath "env:$($Matches[1])" -Value $Matches[2] }
}
$vsCMake = Join-Path $env:DevEnvDir 'CommonExtensions\Microsoft\CMake'
$env:PATH = "$vsCMake\CMake\bin;$vsCMake\Ninja;$env:PATH"

# --- build ---
$build = $cfg.BUILD_DIR
Invoke-Checked 'Configure' {
    cmake -S "$repo\Code" -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBR_JOLT_RAGDOLLS=ON "-DRENEGADE_DLLTOOL=$($cfg.DLLTOOL)"
}
Invoke-Checked 'Build' { cmake --build $build }
$install = @("$build\bin\Renegade.exe", "$build\bin\Renegade.pdb")
if ($All) {
    $install += "$build\bin\scripts.dll", "$build\bin\scripts.pdb", "$build\bin\BandTest.dll",
        "$build\bin\Play Brutal Renegade.exe", "$build\bin\Play Brutal Renegade VR.exe"
}
if ($Vr) {
    $vrBuild = $cfg.VR_BUILD_DIR
    $vrArgs = @('-S', "$repo\Code\RenegadeVR", '-B', $vrBuild, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release')
    if ($cfg.OPENXR_SDK_DIR) { $vrArgs += "-DRVR_OPENXR_SDK_DIR=$($cfg.OPENXR_SDK_DIR)" }
    Invoke-Checked 'VR configure' { cmake @vrArgs }
    Invoke-Checked 'VR build' { cmake --build $vrBuild }
    $install += "$vrBuild\bin\RenegadeVR.dll", "$vrBuild\bin\openxr_loader.dll"
}
foreach ($file in $install) { if (-not (Test-Path -LiteralPath $file)) { throw "The build did not produce $file" } }

# Binaries can end up in public releases, so they must not name this PC's folders.
$latin1 = [Text.Encoding]::GetEncoding(28591)
foreach ($file in $install | Where-Object { $_ -match '\.(exe|dll)$' }) {
    $text = $latin1.GetString([IO.File]::ReadAllBytes($file))
    foreach ($folder in @($repo, (Split-Path $build), $env:USERPROFILE)) {
        if ($text.IndexOf($folder, [StringComparison]::OrdinalIgnoreCase) -ge 0) {
            Write-Warning "$(Split-Path $file -Leaf) contains a folder path of this PC. Do not publish it."
            break
        }
    }
}
if ($NoInstall) { Write-Host 'Build ok. Nothing installed.'; return }

# --- install ---
$test = (Resolve-Path -LiteralPath $cfg.TEST_DIR).ProviderPath.TrimEnd('\')
$running = Get-Process | Where-Object { $_.Path -and $_.Path.StartsWith("$test\", [StringComparison]::OrdinalIgnoreCase) }
if ($running) { throw "Close $($running[0].ProcessName) first: it is running from the test copy." }
$backup = Join-Path $test ('Backup-install-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory -Path $backup | Out-Null
foreach ($file in $install) {
    $name = Split-Path $file -Leaf
    $target = Join-Path $test $name
    if (Test-Path -LiteralPath $target) {
        # Move, then copy: some test copy files are hard links to the real install, and
        # overwriting one in place would change the real install too.
        Move-Item -LiteralPath $target -Destination $backup
    }
    Copy-Item -LiteralPath $file -Destination $target
    if ((Get-FileHash -LiteralPath $file).Hash -ne (Get-FileHash -LiteralPath $target).Hash) {
        throw "$name was not copied correctly. The previous files are in $backup"
    }
    Write-Host "installed $name"
}
"$branch $commit, installed $(Get-Date -Format 'yyyy-MM-dd HH:mm')" | Set-Content -LiteralPath (Join-Path $test 'INSTALLED-BUILD.txt') -Encoding ascii
Write-Host "Done: $branch $commit. Backup of the replaced files: $(Split-Path $backup -Leaf)"
