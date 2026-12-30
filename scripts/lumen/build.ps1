param(
    [string]$ToolsRoot = 'C:\Lumen\.tools',
    [string]$SourceRoot = (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent),
    [string]$BuildRoot = 'C:\Lumen\build-lumen',
    [int]$Jobs = 4,
    [switch]$ConfigureOnly
)
$ErrorActionPreference = 'Stop'
$prefix = Join-Path $ToolsRoot 'msys64\ucrt64'
$javac = Get-ChildItem -LiteralPath (Join-Path $ToolsRoot 'jdk17') -Filter javac.exe -Recurse | Select-Object -First 1
if (-not $javac) { throw 'Run prepare-jdk.ps1 first.' }
$env:JAVA_HOME = Split-Path (Split-Path $javac.FullName -Parent) -Parent
$env:PATH = "$env:JAVA_HOME\bin;$prefix\bin;$(Join-Path $ToolsRoot 'msys64\usr\bin');$env:PATH"
$cmake = Join-Path $prefix 'bin\cmake.exe'
if (-not (Test-Path -LiteralPath $cmake)) { throw 'Run bootstrap-build.ps1 first.' }
$git = (Get-Command git.exe).Source
& $cmake -S $SourceRoot -B $BuildRoot -G Ninja `
    "-DCMAKE_PREFIX_PATH=$prefix" "-DCMAKE_MAKE_PROGRAM=$prefix\bin\ninja.exe" `
    "-DCMAKE_C_COMPILER=$prefix\bin\gcc.exe" "-DCMAKE_CXX_COMPILER=$prefix\bin\g++.exe" `
    "-DGIT_EXECUTABLE=$git" -DCMAKE_BUILD_TYPE=RelWithDebInfo `
    '-DCMAKE_CXX_FLAGS_RELWITHDEBINFO=-O2 -g1 -DNDEBUG' '-DCMAKE_C_FLAGS_RELWITHDEBINFO=-O2 -g1 -DNDEBUG' `
    -DBUILD_TESTING=ON -DENABLE_LTO=OFF
if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed.' }
if (-not $ConfigureOnly) {
    & $cmake --build $BuildRoot --parallel ([Math]::Max(1, [Math]::Min($Jobs, [Environment]::ProcessorCount)))
    if ($LASTEXITCODE -ne 0) { throw 'C++ build failed.' }
}
