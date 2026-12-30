param(
    [string]$BuildRoot = 'C:\Lumen\build-lumen',
    [string]$PackageRoot = 'C:\Lumen\Lumen-1.0',
    [string]$RuntimeRoot = 'C:\Lumen\AgentArtifacts\TestRuntime-1.0',
    [string]$ToolsRoot = 'C:\Lumen\.tools'
)
$ErrorActionPreference = 'Stop'
$prefix = Join-Path $ToolsRoot 'msys64\ucrt64'
$testJava = Get-ChildItem -LiteralPath (Join-Path $ToolsRoot 'jdk17') -Filter java.exe -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
$sourceRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (Select-String -LiteralPath (Join-Path $sourceRoot 'tests\FileSystem_test.cpp') -Pattern 'runPrivileged\s*\(' -Quiet) {
    throw 'Refusing to test a source tree that requests elevation from FileSystem_test.'
}
$marker = Join-Path $RuntimeRoot '.lumen-test-runtime'
if ((Test-Path -LiteralPath $RuntimeRoot) -and -not (Test-Path -LiteralPath $marker) -and
    (Get-ChildItem -LiteralPath $RuntimeRoot -Force | Measure-Object).Count -ne 0) {
    throw 'Test runtime destination is not empty or owned by this script.'
}
New-Item -ItemType Directory -Force -Path $RuntimeRoot | Out-Null
Set-Content -LiteralPath $marker -Value 'Lumen isolated non-interactive test runtime.'
Get-ChildItem -LiteralPath $PackageRoot -File -Filter *.dll | Copy-Item -Destination $RuntimeRoot -Force
Copy-Item -LiteralPath "$prefix\bin\Qt6Test.dll" -Destination $RuntimeRoot -Force
Copy-Item -LiteralPath (Join-Path $BuildRoot 'LauncherTests.exe') -Destination $RuntimeRoot -Force
New-Item -ItemType Directory -Force -Path (Join-Path $RuntimeRoot 'platforms') | Out-Null
Copy-Item -LiteralPath "$prefix\share\qt6\plugins\platforms\qoffscreen.dll" -Destination (Join-Path $RuntimeRoot 'platforms') -Force
# Exercise real SVG icons and user GIF/image packs with the shipped plugins,
# not a developer's globally installed Qt plugins.
foreach ($type in @('iconengines', 'imageformats', 'multimedia')) {
    $source = Join-Path $PackageRoot $type
    if (Test-Path -LiteralPath $source) {
        $target = Join-Path $RuntimeRoot $type
        New-Item -ItemType Directory -Force -Path $target | Out-Null
        Get-ChildItem -LiteralPath $source -File -Filter *.dll | Copy-Item -Destination $target -Force
    }
}
Set-Content -LiteralPath (Join-Path $RuntimeRoot 'qt.conf') -Encoding ASCII -Value "[Paths]`nPrefix=.`nPlugins=."

# Static import audit before starting any test process. Do not rely on the SDK's
# PATH and never launch the file-link helper (it isn't in this directory at all).
foreach ($binary in (Get-ChildItem -LiteralPath $RuntimeRoot -Recurse -File | Where-Object { $_.Extension -in '.exe','.dll' })) {
    $imports = & "$prefix\bin\objdump.exe" -p $binary.FullName 2>$null
    if ($LASTEXITCODE -ne 0) { throw "Cannot audit $($binary.FullName)" }
    foreach ($line in $imports) {
        if ($line -notmatch 'DLL Name:\s*(\S+)') { continue }
        $name = $Matches[1]
        if ($name -match '^(api-ms-win|ext-ms)-') { continue }
        if (-not (Test-Path -LiteralPath (Join-Path $RuntimeRoot $name)) -and
            -not (Test-Path -LiteralPath (Join-Path "$env:WINDIR\System32" $name))) {
            throw "Test runtime is missing $name; no tests have been started."
        }
    }
}

# Missing-DLL and crash dialogs are also disabled for inherited child processes.
Add-Type -TypeDefinition @'
using System.Runtime.InteropServices;
public static class LumenTestErrorMode {
    [DllImport("kernel32.dll")] public static extern uint SetErrorMode(uint mode);
}
'@
$previousMode = [LumenTestErrorMode]::SetErrorMode(0x8003)
$failures = @()
try {
    $listing = & "$prefix\bin\ctest.exe" --test-dir $BuildRoot --show-only=json-v1
    if ($LASTEXITCODE -ne 0) { throw 'Cannot list CTest tests.' }
    $names = foreach ($item in (($listing -join "`n" | ConvertFrom-Json).tests)) {
        if ($item.command.Count -ne 2 -or $item.command[1] -notmatch '^\w+_test$') {
            throw 'Unexpected test command; refusing unattended execution.'
        }
        [pscustomobject]@{ Name = $item.name; Entry = $item.command[1] }
    }
    if (-not $names) { throw 'No tests found in the CTest listing.' }
    foreach ($test in $names) {
        # The upstream suite caused disruptive UAC prompts. Keep it excluded from
        # unattended runs even after fixing it; no symlink permission probes here.
        if ($test.Name -eq 'FileSystem') { Write-Output 'SKIP FileSystem (no unattended link tests)'; continue }
        $report = Join-Path $RuntimeRoot "$($test.Name).txt"
        $info = New-Object System.Diagnostics.ProcessStartInfo
        $info.FileName = Join-Path $RuntimeRoot 'LauncherTests.exe'
        $info.Arguments = "$($test.Entry) -o `"$report,txt`""
        $info.WorkingDirectory = Join-Path $BuildRoot 'tests'
        $info.UseShellExecute = $false
        $info.CreateNoWindow = $true
        $info.EnvironmentVariables['PATH'] = "$RuntimeRoot;$env:WINDIR\System32;$env:WINDIR"
        $info.EnvironmentVariables['QT_PLUGIN_PATH'] = $RuntimeRoot
        $info.EnvironmentVariables['QT_QPA_PLATFORM'] = 'offscreen'
        $info.EnvironmentVariables['QT_MEDIA_BACKEND'] = 'ffmpeg'
        $info.EnvironmentVariables['QT_FFMPEG_DECODING_HW_DEVICE_TYPES'] = ','
        if ($test.Name -eq 'LumenLaunchDefaults' -and $testJava -and -not $env:LUMEN_TEST_JAVA) {
            $info.EnvironmentVariables['LUMEN_TEST_JAVA'] = $testJava.FullName
        }
        $process = [Diagnostics.Process]::Start($info)
        if (-not $process.WaitForExit(120000)) {
            $process.Kill()
            $failures += $test.Name
            Write-Output "TIMEOUT $($test.Name)"
        } elseif ($process.ExitCode -ne 0) {
            $failures += $test.Name
            Write-Output "FAIL $($test.Name) ($($process.ExitCode))"
            if (Test-Path -LiteralPath $report) { Get-Content -LiteralPath $report -Tail 30 }
        } else {
            Write-Output "PASS $($test.Name)"
        }
        $process.Dispose()
    }
} finally {
    [void][LumenTestErrorMode]::SetErrorMode($previousMode)
}
if ($failures.Count) { throw "Failed suites: $($failures -join ', ')" }
Write-Output 'All selected suites passed, without shell execution or elevation.'
