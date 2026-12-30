param(
    [Parameter(Mandatory=$true)][string]$RuntimeRoot,
    [string]$ToolsRoot = 'C:\Lumen\.tools',
    [string]$ArtifactsRoot = 'C:\Lumen\AgentArtifacts',
    [string]$OutputRoot = 'C:\Lumen\Releases'
)
$ErrorActionPreference = 'Stop'
$sourceRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$info = (Get-Item -LiteralPath (Join-Path $RuntimeRoot 'lumen.exe')).VersionInfo
if ($info.ProductName -ne 'Lumen' -or $info.ProductVersion -notmatch '^(\d+\.\d+\.\d+)\.0$') {
    throw 'A versioned Lumen runtime is required.'
}
$version = $Matches[1]
$numericVersion = "$version.0"
if ($version -match '^(\d+\.\d+)\.0$') { $version = $Matches[1] }
$compiler = Join-Path $ToolsRoot 'inno-6.7.4\ISCC.exe'
if (-not (Test-Path -LiteralPath $compiler)) { throw 'Run bootstrap-inno.ps1 first.' }
New-Item -ItemType Directory -Force -Path $OutputRoot | Out-Null
$output = Join-Path $OutputRoot "Lumen-Setup-$version.exe"
if (Test-Path -LiteralPath $output) { throw 'Installer output already exists. Select a new output folder.' }
$buildId = [DateTime]::UtcNow.ToString('yyyyMMdd-HHmmss') + '-' + [Guid]::NewGuid().ToString('N').Substring(0, 8)
$work = Join-Path $ArtifactsRoot "InstallerBuild-$version-$buildId"
$payload = Join-Path $work 'payload'
$include = Join-Path $work 'files.iss'
$manifest = Join-Path $work 'payload.sha256.json'
$artwork = Join-Path $work 'artwork'
$env:UV_CACHE_DIR = Join-Path $ArtifactsRoot 'uv-cache'
& uv run --no-project python (Join-Path $PSScriptRoot 'installer\payload.py') --runtime $RuntimeRoot --output $payload `
    --version $version --manifest $manifest --include $include
if ($LASTEXITCODE -ne 0) { throw 'Clean-payload validation failed. Compiler was not started.' }
& uv run --no-project --with pillow python (Join-Path $PSScriptRoot 'installer\prepare-artwork.py') `
    --logo (Join-Path $sourceRoot 'program_info\branding\lumen.png') --output $artwork
if ($LASTEXITCODE -ne 0) { throw 'Installer branding preparation failed.' }
& $compiler "/DLumenVersion=$version" "/DLumenFileVersion=$numericVersion" "/DFilesInclude=$include" "/DArtworkRoot=$artwork" "/DSourceRoot=$sourceRoot" `
    "/O$OutputRoot" (Join-Path $PSScriptRoot 'installer\Lumen.iss')
if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $output)) { throw 'Installer compilation failed.' }
$hash = (Get-FileHash -LiteralPath $output -Algorithm SHA256).Hash.ToLowerInvariant()
[IO.File]::WriteAllText("$output.sha256", "$hash  $([IO.Path]::GetFileName($output))`n", [Text.Encoding]::ASCII)
Write-Output "Built clean per-user AMOLED installer: $output"
Write-Output "Clean payload SHA-256 manifest: $manifest"
Write-Output 'The installer was built, not installed. It does not contain user profiles or Minecraft files.'
