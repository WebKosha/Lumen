param(
    [string]$PackageRoot = 'C:\Lumen\Lumen-1.0',
    [string]$RuntimeRoot = 'C:\Lumen\AgentArtifacts\TestRuntime-1.0',
    [string]$ToolsRoot = 'C:\Lumen\.tools'
)
$ErrorActionPreference = 'Stop'
if (-not (Test-Path -LiteralPath (Join-Path $RuntimeRoot '.lumen-test-runtime'))) {
    throw 'Run test.ps1 first to prepare an audited isolated runtime.'
}
$prefix = Join-Path $ToolsRoot 'msys64\ucrt64'
Copy-Item -LiteralPath (Join-Path $PackageRoot 'platforms\qwindows.dll') -Destination (Join-Path $RuntimeRoot 'platforms') -Force
foreach ($binary in (Get-ChildItem -LiteralPath $RuntimeRoot -Recurse -File | Where-Object { $_.Extension -in '.exe','.dll' })) {
    $imports = & "$prefix\bin\objdump.exe" -p $binary.FullName 2>$null
    if ($LASTEXITCODE -ne 0) { throw "Cannot audit $($binary.FullName)" }
    foreach ($line in $imports) {
        if ($line -notmatch 'DLL Name:\s*(\S+)') { continue }
        $name = $Matches[1]
        if ($name -match '^(api-ms-win|ext-ms)-') { continue }
        if (-not (Test-Path -LiteralPath (Join-Path $RuntimeRoot $name)) -and
            -not (Test-Path -LiteralPath (Join-Path "$env:WINDIR\System32" $name))) {
            throw "Native test runtime is missing $name; no test was started."
        }
    }
}
Add-Type -TypeDefinition @'
using System.Runtime.InteropServices;
public static class LumenNativeTestErrorMode {
    [DllImport("kernel32.dll")] public static extern uint SetErrorMode(uint mode);
}
'@
$previousMode = [LumenNativeTestErrorMode]::SetErrorMode(0x8003)
try {
    $report = Join-Path $RuntimeRoot 'LumenNativeTitlebar.txt'
    $info = New-Object System.Diagnostics.ProcessStartInfo
    $info.FileName = Join-Path $RuntimeRoot 'LauncherTests.exe'
    # This function creates an HWND without ever showing a window. It does not
    # start Application, the launcher, Java, a shell, a file helper or the game.
    $info.Arguments = "LumenAppearance_test nativeTitlebarUsesThemeColors setupWizardUsesApplicationChrome -o `"$report,txt`""
    $info.WorkingDirectory = $RuntimeRoot
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.EnvironmentVariables['PATH'] = "$RuntimeRoot;$env:WINDIR\System32;$env:WINDIR"
    $info.EnvironmentVariables['QT_PLUGIN_PATH'] = $RuntimeRoot
    $info.EnvironmentVariables['QT_QPA_PLATFORM'] = 'windows'
    $process = [Diagnostics.Process]::Start($info)
    if (-not $process.WaitForExit(30000)) {
        $process.Kill()
        throw 'Native titlebar test timed out.'
    }
    Get-Content -LiteralPath $report
    if ($process.ExitCode -ne 0) { throw 'Native titlebar/icon test failed.' }
    $process.Dispose()
} finally {
    [void][LumenNativeTestErrorMode]::SetErrorMode($previousMode)
}
