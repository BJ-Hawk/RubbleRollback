# SPDX-License-Identifier: GPL-3.0-only
param([Parameter(Mandatory=$true)][string]$SdkInclude)
$ErrorActionPreference='Stop'
$include=(Resolve-Path -LiteralPath $SdkInclude).Path
if (!(Test-Path -LiteralPath (Join-Path $include 'vise_game.hpp'))) {throw 'Expected the VISE SDK include folder'}
$null=Get-Command cl.exe -ErrorAction Stop
$build=Join-Path $PSScriptRoot 'build'
$null=New-Item -ItemType Directory -Force -Path $build
Push-Location -LiteralPath $build
try {
    $cpp=@('/nologo','/std:c++20','/EHsc','/O2','/W4','/WX','/utf-8','/permissive-','/MT',"/I$include")
    & rc.exe /nologo /i ..\src /fo hydraulics.res ..\src\hydraulics.rc
    if($LASTEXITCODE -ne 0){throw 'Audio resource build failed'}
    & cl.exe @cpp /LD /Fe:RubbleRollback.asi ..\src\plugin.cpp hydraulics.res /link /MACHINE:X64 /INCREMENTAL:NO /DYNAMICBASE /NXCOMPAT /Brepro
    if($LASTEXITCODE -ne 0){throw 'Plugin build failed'}
    foreach($test in @('inputs','geometry','straps','operations','integration','handoff','hydraulics','asi_host')){
        $extra=@()
        if($test -eq 'hydraulics'){ $extra=@('hydraulics.res') }
        & cl.exe @cpp "/Fe:$test.exe" "..\tests\$test.cpp" @extra
        if($LASTEXITCODE -ne 0){throw "Build failed for $test"}
        $program=Join-Path $build "$test.exe"
        if($test -eq 'asi_host'){ & $program (Join-Path $build 'RubbleRollback.asi') }else{ & $program }
        if($LASTEXITCODE -ne 0){throw "Test failed for $test"}
    }
    Get-FileHash -LiteralPath (Join-Path $build 'RubbleRollback.asi') -Algorithm SHA256
} finally {
    Pop-Location
}
