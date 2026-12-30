param(
    [string]$BuildRoot = 'C:\Lumen\build-lumen',
    [string]$Destination = 'C:\Lumen\Lumen-1.0',
    [string]$ToolsRoot = 'C:\Lumen\.tools'
)
$ErrorActionPreference = 'Stop'
$prefix = Join-Path $ToolsRoot 'msys64\ucrt64'
$env:PATH = "$prefix\bin;$env:PATH"
$marker = Join-Path $Destination '.lumen-package'
$destinationExe = [IO.Path]::GetFullPath((Join-Path $Destination 'lumen.exe'))
foreach ($running in (Get-Process -Name lumen -ErrorAction SilentlyContinue)) {
    if ($running.Path -eq $destinationExe) {
        throw 'This package is open. Select a different destination; the running launcher will not be closed or replaced.'
    }
}
if ((Test-Path -LiteralPath $Destination) -and -not (Test-Path -LiteralPath $marker) -and
    (Get-ChildItem -Force -LiteralPath $Destination | Measure-Object).Count -ne 0) {
    throw 'Destination is not an empty directory or a package created by this script.'
}
if ((Test-Path -LiteralPath $Destination) -and
    (Get-ChildItem -LiteralPath $Destination -File -Filter *.exe | Where-Object { $_.Name -notin @('lumen.exe', 'lumen_filelink.exe') })) {
    throw 'Destination contains older or unrelated executables. Select a new empty directory; existing files have not been changed.'
}
New-Item -ItemType Directory -Force -Path $Destination | Out-Null
Set-Content -LiteralPath $marker -Value 'Lumen portable package; generated without elevation.'
# Install only runtime targets. The upstream "bundle" component contains a
# configure-time absolute Program Files path for qtlogging.ini, ignoring --prefix.
# Deploy the dependencies explicitly instead; never write outside Destination.
& "$prefix\bin\cmake.exe" --install $BuildRoot --prefix $Destination --component Runtime
if ($LASTEXITCODE -ne 0) { throw 'Portable runtime target installation failed.' }
$jarsDestination = Join-Path $Destination 'jars'
New-Item -ItemType Directory -Force -Path $jarsDestination | Out-Null
foreach ($jar in @('JavaCheck.jar', 'NewLaunch.jar', 'NewLaunchLegacy.jar')) {
    $builtJar = Join-Path (Join-Path $BuildRoot 'jars') $jar
    if (-not (Test-Path -LiteralPath $builtJar)) { throw "Build output is missing $jar" }
    Copy-Item -LiteralPath $builtJar -Destination (Join-Path $jarsDestination $jar) -Force
}
$executables = @(Get-ChildItem -LiteralPath $Destination -Filter *.exe -File | Where-Object { $_.BaseName -notlike '*_filelink' })
if ($executables.Count -ne 1) { throw 'Expected exactly one launcher executable in the package.' }
& "$prefix\bin\windeployqt.exe" $executables[0].FullName --dir $Destination --plugindir $Destination `
    --qtpaths "$prefix\bin\qtpaths6.exe" --no-translations --no-compiler-runtime --no-opengl-sw `
    --no-quick-import --no-system-d3d-compiler --no-system-dxc-compiler --skip-plugin-types generic,networkinformation
if ($LASTEXITCODE -ne 0) { throw 'Qt runtime deployment failed.' }
$sourceEntry = Get-Content -LiteralPath (Join-Path $BuildRoot 'CMakeCache.txt') | Where-Object { $_ -like 'CMAKE_HOME_DIRECTORY:INTERNAL=*' } | Select-Object -First 1
if (-not $sourceEntry) { throw 'Cannot determine the source root from CMakeCache.txt.' }
$sourceRoot = ($sourceEntry -split '=', 2)[1]
$skinArchive=Join-Path $sourceRoot 'program_info\skin-loaders.zip'
if(-not(Test-Path -LiteralPath $skinArchive)){throw 'Build the bundled skin loader archive before packaging.'}
Copy-Item -LiteralPath $skinArchive -Destination (Join-Path $Destination 'skin-loaders.zip') -Force
Copy-Item -LiteralPath (Join-Path $sourceRoot 'launcher\qtlogging.ini') -Destination (Join-Path $Destination 'qtlogging.ini')
Copy-Item -LiteralPath (Join-Path $sourceRoot 'docs\COPYING.md') -Destination (Join-Path $Destination 'COPYING.md')
Copy-Item -LiteralPath (Join-Path $sourceRoot 'LICENSE') -Destination (Join-Path $Destination 'LICENSE') -Force
Copy-Item -LiteralPath (Join-Path $sourceRoot 'program_info\translations\upstream\LICENSE') -Destination (Join-Path $Destination 'TRANSLATIONS-LICENSE.txt') -Force
Copy-Item -LiteralPath (Join-Path $sourceRoot 'program_info\translations\NOTICE.md') -Destination (Join-Path $Destination 'TRANSLATIONS-NOTICE.md') -Force
Copy-Item -LiteralPath (Join-Path $sourceRoot 'program_info\metadata\NOTICE.md') -Destination (Join-Path $Destination 'COMPONENT-METADATA-NOTICE.md') -Force
Copy-Item -LiteralPath (Join-Path $sourceRoot 'program_info\portable.txt') -Destination (Join-Path $Destination 'portable.txt') -Force
Copy-Item -LiteralPath (Join-Path $sourceRoot 'program_info\branding\lumen.png') -Destination (Join-Path $Destination 'Lumen.png') -Force
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'PORTABLE-README.txt') -Destination (Join-Path $Destination 'README.txt')
Copy-Item -LiteralPath (Join-Path $sourceRoot 'docs\MCP.md') -Destination (Join-Path $Destination 'MCP.md')
Copy-Item -LiteralPath (Join-Path $sourceRoot 'docs\MINECRAFT-COMMON-OPTIONS.md') -Destination (Join-Path $Destination 'MINECRAFT-COMMON-OPTIONS.md')
Copy-Item -LiteralPath (Join-Path $sourceRoot 'docs\LOCAL-SKINS.md') -Destination (Join-Path $Destination 'LOCAL-SKINS.md')
Copy-Item -LiteralPath (Join-Path $sourceRoot 'docs\ACCOUNTS.md') -Destination (Join-Path $Destination 'ACCOUNTS.md')
Copy-Item -LiteralPath (Join-Path $sourceRoot 'docs\BRAND-ASSETS-NOTICE.md') -Destination (Join-Path $Destination 'BRAND-ASSETS-NOTICE.md')

if ($executables[0].Name -ne 'lumen.exe') { throw 'Rebranded package must contain lumen.exe, not an inherited executable.' }
if (Get-ChildItem -LiteralPath $Destination -File -Filter '*updater*.exe') { throw 'An inherited standalone updater must not be shipped with Lumen.' }

# Audit every EXE and plugin, including the optional file-link helper. Checking
# imports does not launch any of them, so a missing DLL cannot open a dialog.
$queue = New-Object 'System.Collections.Generic.Queue[string]'
$seen = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
Get-ChildItem -LiteralPath $Destination -Recurse -File | Where-Object { $_.Extension -in '.exe','.dll' } | ForEach-Object { $queue.Enqueue($_.FullName) }
while ($queue.Count -gt 0) {
    $binary = $queue.Dequeue()
    if (-not $seen.Add($binary)) { continue }
    $imports = & "$prefix\bin\objdump.exe" -p $binary 2>$null
    if ($LASTEXITCODE -ne 0) { throw "Cannot inspect PE imports: $binary" }
    foreach ($line in $imports) {
        if ($line -notmatch 'DLL Name:\s*(\S+)') { continue }
        $name = $Matches[1]
        if ($name -match '^(api-ms-win|ext-ms)-' -or (Test-Path -LiteralPath (Join-Path "$env:WINDIR\System32" $name))) { continue }
        $target = Join-Path $Destination $name
        if (-not (Test-Path -LiteralPath $target)) {
            $dependency = Join-Path "$prefix\bin" $name
            if (-not (Test-Path -LiteralPath $dependency)) { throw "Missing runtime dependency: $name (required by $binary)" }
            Copy-Item -LiteralPath $dependency -Destination $target
        }
        $queue.Enqueue($target)
    }
}
@'
[Paths]
Prefix=.
Plugins=.
Translations=translations
'@ | Set-Content -LiteralPath (Join-Path $Destination 'qt.conf') -Encoding ASCII
Copy-Item -LiteralPath (Join-Path $sourceRoot 'docs\MULTIMEDIA-NOTICE.md') -Destination (Join-Path $Destination 'MULTIMEDIA-NOTICE.md') -Force
& uv run python (Join-Path $PSScriptRoot 'collect-runtime-notices.py') --sdk (Join-Path $ToolsRoot 'msys64') --package $Destination
if ($LASTEXITCODE -ne 0) { throw 'Collecting runtime license notices failed.' }
Write-Output "Portable package and recursive DLL audit complete: $Destination"
