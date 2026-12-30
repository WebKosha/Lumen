param([string]$ToolsRoot = 'C:\Lumen\.tools')

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$archiveName = 'msys2-base-x86_64-20261216.tar.xz'
$archiveHash = '4fc0648206189b7a97146dcd52ab305e26f64475910d7933f2e905d3d5c2b702'
$bash = Join-Path $ToolsRoot 'msys64\usr\bin\bash.exe'
New-Item -ItemType Directory -Force -Path $ToolsRoot | Out-Null
if (-not (Test-Path -LiteralPath $bash)) {
    if ((Get-PSDrive -Name ([IO.Path]::GetPathRoot($ToolsRoot).Substring(0, 1))).Free -lt 6GB) {
        throw 'At least 6 GiB of free space is required for the SDK and builds.'
    }
    $archive = Join-Path $ToolsRoot $archiveName
    if (-not (Test-Path -LiteralPath $archive)) {
        Invoke-WebRequest -UseBasicParsing -Uri "https://github.com/msys2/msys2-installer/releases/download/2026-12-16/$archiveName" -OutFile $archive
    }
    if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant() -ne $archiveHash) {
        throw 'MSYS2 archive integrity check failed.'
    }
    & tar.exe -xf $archive -C $ToolsRoot
    if ($LASTEXITCODE -ne 0) { throw 'Could not extract the MSYS2 SDK.' }
}

$env:MSYSTEM = 'UCRT64'
$env:MSYS2_PATH_TYPE = 'minimal'
$env:CHERE_INVOKING = '1'
# MSYS2 runtime upgrades require a fresh shell, hence the two separate invocations.
& $bash -lc 'pacman -Syu --noconfirm'
if ($LASTEXITCODE -ne 0) { throw 'MSYS2 core update failed; rerun this script after reviewing its output.' }
& $bash -lc 'pacman -Syu --noconfirm'
if ($LASTEXITCODE -ne 0) { throw 'MSYS2 package update failed.' }
$packages = @(
    'gcc', 'cmake', 'ninja', 'qt6-base', 'qt6-svg', 'qt6-networkauth', 'qt6-multimedia',
    'extra-cmake-modules', 'cmark', 'libarchive', 'qrencode', 'tomlplusplus', 'zlib', 'pkgconf'
) | ForEach-Object { "mingw-w64-ucrt-x86_64-$_" }
& $bash -lc ('pacman -S --needed --noconfirm ' + ($packages -join ' '))
if ($LASTEXITCODE -ne 0) { throw 'Installing build dependencies failed.' }
& $bash -lc 'pacman -S --needed --noconfirm git'
if ($LASTEXITCODE -ne 0) { throw 'Installing the build-time Git dependency failed.' }
& (Join-Path $PSScriptRoot 'prepare-jdk.ps1') -ToolsRoot $ToolsRoot
Write-Output "Build SDK ready: $ToolsRoot (system PATH unchanged)."
