param(
    [string]$ToolsRoot = 'C:\Lumen\.tools'
)
$ErrorActionPreference = 'Stop'
$version = '6.7.4'
$expectedHash = 'A549929319F9120716677C685535CA4671E4B937B5FDC87E2585F32D8EB30E8C'
$destination = Join-Path $ToolsRoot "inno-$version"
$compiler = Join-Path $destination 'ISCC.exe'
if (Test-Path -LiteralPath $compiler) {
    if ((Get-Item -LiteralPath $compiler).VersionInfo.FileVersion -notlike "$version*") {
        throw 'Unexpected Inno Setup compiler version; existing tools were not replaced.'
    }
    Write-Output "Inno Setup $version is already available: $compiler"
    return
}
if ((Test-Path -LiteralPath $destination) -and (Get-ChildItem -LiteralPath $destination -Force)) {
    throw 'Inno Setup destination is not empty. Select another tools root.'
}
$downloads = Join-Path $ToolsRoot 'downloads'
New-Item -ItemType Directory -Force -Path $downloads | Out-Null
$setup = Join-Path $downloads "innosetup-$version.exe"
if (-not (Test-Path -LiteralPath $setup)) {
    Invoke-WebRequest -UseBasicParsing -Uri "https://github.com/jrsoftware/issrc/releases/download/is-6_7_4/innosetup-$version.exe" `
        -OutFile $setup -TimeoutSec 120
}
if ((Get-FileHash -LiteralPath $setup -Algorithm SHA256).Hash -ne $expectedHash) {
    throw 'Official Inno Setup download failed its pinned SHA-256 check. Nothing was executed.'
}
$signature = Get-AuthenticodeSignature -LiteralPath $setup
if ($signature.Status -ne 'Valid') {
    throw "Inno Setup Authenticode validation failed ($($signature.Status)). Nothing was executed."
}
# Inno Setup itself supports portable extraction. No IDE registration,
# file associations, shortcuts, administrator prompt or system-wide install.
$arguments = @('/PORTABLE=1', '/CURRENTUSER', '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/SP-', '/NOICONS',
    ('/DIR="' + $destination + '"'), ('/LOG="' + (Join-Path $downloads 'inno-portable-extraction.log') + '"'))
$process = Start-Process -FilePath $setup -ArgumentList $arguments -Wait -PassThru
if ($process.ExitCode -ne 0 -or -not (Test-Path -LiteralPath $compiler)) {
    throw "Portable compiler extraction failed ($($process.ExitCode))."
}
Write-Output "Verified official Inno Setup $version, extracted portably: $compiler"
Write-Output "Signer: $($signature.SignerCertificate.Subject)"
