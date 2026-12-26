[CmdletBinding()]
param([switch]$NoInstaller,[string]$DevRoot="$env:LOCALAPPDATA\DJI4G-Dev")
$ErrorActionPreference='Stop'
Push-Location $PSScriptRoot
try {
    $dir='..\build\native'
    New-Item -ItemType Directory -Path $dir -Force | Out-Null
$bin="$DevRoot\llvm-mingw-20261215-ucrt-x86_64\bin"
$cc="$bin\clang++.exe"
$opts=@('-std=c++17','-Os','-static','-fno-rtti','-Wall','-Wextra','-Wno-missing-field-initializers','-Wl,-s')
$libs=@('-lsetupapi','-lwinusb','-lcfgmgr32','-liphlpapi','-lws2_32','-lshell32','-lole32','-luuid','-lgdi32','-lcomctl32','-lcomdlg32','-ldwmapi','-lwinmm','-lcrypt32')

    Copy-Item -LiteralPath ..\tools\VoiceRoute.ps1 -Destination "$dir\VoiceRoute.ps1" -Force
    & ..\tools\Write-Notices.ps1 -OutputFile "$dir\ThirdPartyNotices.txt" -DevRoot $DevRoot
    & powershell.exe -NoProfile -NonInteractive -ExecutionPolicy RemoteSigned -File ..\tests\VoiceRoute.Tests.ps1
    if($LASTEXITCODE){throw 'voice route tests failed'}
    $wix="$DevRoot\wix314"
    & "$bin\windres.exe" app.rc -o "$dir\app.res.o"
    if($LASTEXITCODE){throw 'resource build failed'}
    & $cc @opts check.cpp -o "$dir\Check.exe" @libs
    if($LASTEXITCODE){throw 'check build failed'}
    & "$dir\Check.exe"
    if($LASTEXITCODE){throw 'offline tests failed'}
    & $cc @opts ..\tests\AudioSimulation.cpp -o "$dir\AudioSimulation.exe" @libs
    if($LASTEXITCODE){throw 'audio simulation build failed'}
    & "$dir\AudioSimulation.exe"
    if($LASTEXITCODE){throw 'audio simulation failed'}
    & $cc @opts ..\tests\DesktopRegression.cpp -o "$dir\DesktopRegression.exe" @libs
    if($LASTEXITCODE){throw 'desktop regression build failed'}
    & "$dir\DesktopRegression.exe"
    if($LASTEXITCODE){throw 'desktop regression failed'}
    & $cc @opts ..\tools\CloseVoiceUsb.cpp -o "$dir\CloseVoiceUsb.exe" @libs
    if($LASTEXITCODE){throw 'USB maintenance utility build failed'}
    & $cc @opts main.cpp "$dir\app.res.o" -municode -mwindows -o "$dir\DJI4G.exe" @libs
    if($LASTEXITCODE){throw 'app build failed'}
    if(!$NoInstaller){
        & "$wix\candle.exe" -nologo -arch x64 setup.wxs -out "$dir\setup.wixobj"
        if($LASTEXITCODE){throw 'MSI compile failed'}
        & "$wix\light.exe" -nologo -spdb "$dir\setup.wixobj" -out "$dir\DJI4G-Setup.msi"
        if($LASTEXITCODE){throw 'MSI link failed'}
    }
    Get-Item "$dir\DJI4G.exe" | Select-Object FullName,Length
} finally {Pop-Location}
