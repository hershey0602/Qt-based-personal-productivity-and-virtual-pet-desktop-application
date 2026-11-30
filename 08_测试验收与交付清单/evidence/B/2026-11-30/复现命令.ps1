param(
    [string]$Repository = 'C:\Users\hi\Desktop\FocusGardenRepo-B',
    [string]$QtPrefix = 'D:\qt\6.11.2\mingw_64',
    [string]$CompilerBin = 'D:\qt\Tools\mingw1310_64\bin',
    [string]$CMakeBin = 'D:\qt\Tools\CMake_64\bin',
    [string]$NinjaBin = 'D:\qt\Tools\Ninja',
    [string]$Build = 'C:\Users\hi\Desktop\FocusGarden-build-b-fix',
    [string]$Combination = 'C:\Users\hi\Desktop\FocusGarden-combination-b-final',
    [string]$CombinationBuild = 'C:\Users\hi\Desktop\FocusGarden-build-combination-b-final',
    [switch]$Real25
)
$ErrorActionPreference = 'Stop'
$env:PATH = "$CompilerBin;$QtPrefix\bin;$NinjaBin;" + $env:PATH
$env:QT_PLUGIN_PATH = "$QtPrefix\plugins"
function Assert-Success {
    if ($LASTEXITCODE -ne 0) { throw "Command exited with $LASTEXITCODE" }
}
& "$CMakeBin\cmake.exe" -S "$Repository\Qt_UI_Starter" -B $Build -G Ninja `
    -DCMAKE_BUILD_TYPE=Debug "-DCMAKE_PREFIX_PATH=$QtPrefix" -DBUILD_TESTING=ON
Assert-Success
& "$CMakeBin\cmake.exe" --build $Build --parallel 4
Assert-Success
& "$CMakeBin\ctest.exe" --test-dir $Build --verbose --output-on-failure
Assert-Success
# Destination must not exist. No C/D files are merged into the B Git branch.
& "$PSScriptRoot\prepare-combination.ps1" -Repository $Repository -Destination $Combination
& "$CMakeBin\cmake.exe" -S "$Combination\Qt_UI_Starter" -B $CombinationBuild -G Ninja `
    -DCMAKE_BUILD_TYPE=Debug "-DCMAKE_PREFIX_PATH=$QtPrefix" -DBUILD_TESTING=ON
Assert-Success
& "$CMakeBin\cmake.exe" --build $CombinationBuild --parallel 4
Assert-Success
& "$CMakeBin\ctest.exe" --test-dir $CombinationBuild --verbose --output-on-failure
Assert-Success
$env:PATH = "$CombinationBuild;" + $env:PATH
$env:FG_B_EVIDENCE = Join-Path $env:TEMP 'fg-b-live-replay'
& "$CombinationBuild\tests\b\fg_tests_b_regression.exe" -platform windows `
    -o "$env:TEMP/b-regression-replay.txt,txt" -v1
Assert-Success
& "$CombinationBuild\tests\b\fg_b_live_acceptance.exe" liveVisualsAndSettings `
    -platform windows -o "$env:TEMP/b-visuals-replay.txt,txt" -v1
Assert-Success
if ($Real25) {
    $env:QTEST_FUNCTION_TIMEOUT = '1800000'
    & "$CombinationBuild\tests\b\fg_b_live_acceptance.exe" real25MinutesAndLiveRestart `
        -platform windows -o "$env:TEMP/b-live25-replay.txt,txt" -v1
    Assert-Success
}
# Supplemental acceptance is A's unmodified historical test source.
& "$CMakeBin\cmake.exe" -S "$Repository\08_测试验收与交付清单\evidence\A\2026-11-29" `
    -B "$env:TEMP\fg-b-supplement-replay" -G Ninja -DCMAKE_BUILD_TYPE=Debug `
    "-DCMAKE_PREFIX_PATH=$QtPrefix" "-DFG_COMBINATION_SOURCE=$Combination\Qt_UI_Starter" `
    "-DFG_COMBINATION_BUILD=$CombinationBuild"
Assert-Success
& "$CMakeBin\cmake.exe" --build "$env:TEMP\fg-b-supplement-replay" --parallel 4
Assert-Success
& "$env:TEMP\fg-b-supplement-replay\a_acceptance.exe" -platform offscreen `
    -o "$env:TEMP/b-supplement-replay.txt,txt" -v1
# The recorded C/D versions have two known failures; retain the true exit code.
Write-Output "Supplemental acceptance exit=$LASTEXITCODE"
