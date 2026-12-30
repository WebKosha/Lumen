param([string]$ToolsRoot = 'C:\Lumen\.tools')
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$destination = Join-Path $ToolsRoot 'jdk17'
if (Get-ChildItem -LiteralPath $destination -Filter javac.exe -Recurse -ErrorAction SilentlyContinue) { return }
$assets = Invoke-RestMethod -Uri 'https://api.adoptium.net/v3/assets/latest/17/hotspot?architecture=x64&image_type=jdk&os=windows&vendor=eclipse'
$package = $assets[0].binary.package
if (-not $package.link.StartsWith('https://') -or $package.checksum -notmatch '^[0-9a-f]{64}$') { throw 'Unexpected JDK download metadata.' }
New-Item -ItemType Directory -Force -Path $destination | Out-Null
$archive = Join-Path $ToolsRoot 'temurin-jdk17.zip'
Invoke-WebRequest -UseBasicParsing -Uri $package.link -OutFile $archive
if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant() -ne $package.checksum) { throw 'JDK integrity check failed.' }
Expand-Archive -LiteralPath $archive -DestinationPath $destination
$assets[0] | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath (Join-Path $ToolsRoot 'jdk17-source.json') -Encoding UTF8
Write-Output "Java 17 build SDK ready: $destination"
