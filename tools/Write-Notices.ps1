# Include original license notices from the pinned build toolchain.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$OutputFile,
    [string]$DevRoot=(Join-Path $env:LOCALAPPDATA 'DJI4G-Dev')
)
$ErrorActionPreference='Stop'
$toolchain=Join-Path $DevRoot 'llvm-mingw-20261215-ucrt-x86_64'
$licenses=Join-Path $toolchain 'x86_64-w64-mingw32\share\mingw32'
$files=@((Join-Path $toolchain 'LICENSE.TXT'))
foreach($name in 'COPYING','COPYING.MinGW-w64.txt','COPYING.MinGW-w64-runtime.txt','COPYING.winpthreads.txt','COPYING.winstorecompat.txt'){
    $files+=Join-Path $licenses $name
}
$nl=[Environment]::NewLine
$text="DJI 4G Desktop | Windows runtime notices"+$nl+"LLVM-MinGW 20261215 x86_64 UCRT"+$nl
foreach($file in $files){
    $text+=$nl+"---- "+[IO.Path]::GetFileName($file)+" ----"+$nl+[IO.File]::ReadAllText($file)+$nl
}
[IO.File]::WriteAllText($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputFile),$text,[Text.UTF8Encoding]::new($false))
