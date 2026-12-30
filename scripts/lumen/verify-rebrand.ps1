param(
    [string]$BuildRoot = 'C:\Lumen\build-lumen',
    [Parameter(Mandatory=$true)][string]$PackageRoot
)
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PackageRoot 'lumen.exe'
if (-not (Test-Path -LiteralPath $exe)) { throw 'lumen.exe is missing.' }
$version = (Get-Item -LiteralPath $exe).VersionInfo
if ($version.ProductName -ne 'Lumen' -or $version.FileDescription -ne 'Lumen') {
    throw 'Windows product metadata is not Lumen.'
}
if (-not (Test-Path -LiteralPath (Join-Path $PackageRoot 'portable.txt'))) { throw 'Portable data marker is missing.' }
if (Get-ChildItem -LiteralPath $PackageRoot -File -Filter '*updater*.exe') { throw 'Updater executable is present.' }
if (Get-ChildItem -LiteralPath $PackageRoot -File -Filter '*freesm*.exe') { throw 'Old product executable is present.' }
$graph = Get-Content -LiteralPath (Join-Path $BuildRoot 'build.ninja') -Raw
if ($graph -match '/updater/|/news/|NewsDialog\.cpp|UpdateAvailableDialog\.cpp') {
    throw 'The build still compiles an inherited application updater or news service.'
}
$config = Get-Content -LiteralPath (Join-Path $BuildRoot 'buildconfig\BuildConfig.cpp') -Raw
if ($config -match 'UPDATER_ENABLED|UPDATER_GITHUB_REPO|NEWS_RSS_URL|NEWS_OPEN_URL') {
    throw 'Removed updater/news configuration is still present.'
}
foreach ($name in @('LOGIN_CALLBACK_URL','BUG_TRACKER_URL','DISCORD_URL','TELEGRAM_URL','SUBREDDIT_URL')) {
    if ($config -notmatch ($name + '\s*=\s*""')) { throw "Inherited service is configured: $name" }
}
$manifest = Get-Content -LiteralPath (Join-Path $BuildRoot 'program_info\lumen.manifest') -Raw
if ($manifest -notmatch 'requestedExecutionLevel level="asInvoker"') { throw 'Unexpected execution privilege level.' }
Write-Output "PASS Lumen product metadata: $($version.ProductVersion)"
Write-Output 'PASS inherited updater/news absent from build graph and package'
if ($graph -notmatch 'updates/Client\.cpp') { throw 'Lumen GitHub Releases update client is missing.' }
Write-Output 'PASS Lumen-only update client is present; inherited updater remains absent'
Write-Output 'PASS inherited service URLs empty'
Write-Output 'PASS asInvoker manifest; no executable was started by this audit'
