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
# Ship the attribution list as plain text alongside the unmodified runtime
# notices. It must remain readable without a browser or repository access.
$doc=[IO.File]::ReadAllText((Join-Path $PSScriptRoot '..\docs\ACKNOWLEDGMENTS.md'))
$links=[Collections.Generic.List[string]]::new()
$renderLink=[Text.RegularExpressions.MatchEvaluator]{
    param($match)
    $label=$match.Groups[1].Value
    $url=$match.Groups[2].Value
    if(!$url.StartsWith('https://')){return $label}
    $links.Add($label+$nl+'    '+$url)
    return "$label [$($links.Count)]"
}
$text="DJI 4G Desktop"+$nl+$nl
foreach($line in ($doc -split '\r?\n')){
    if($line -match '^\|\s*---' -or $line -match '^\[[^\]]+\]\(\.\./README\.md\)'){continue}
    $plain=[regex]::Replace($line,'\[([^\]]+)\]\(([^\)]+)\)',$renderLink)
    $plain=$plain -replace '^#+\s+','' -replace '\*\*|`',''
    if($plain.StartsWith('|')){
        $plain=($plain.Trim('|').Trim() -replace '\s*\|\s*',($nl+'    '))+$nl
    }
    $text+=$plain+$nl
}
if(!$links.Count){throw 'No source references in ACKNOWLEDGMENTS.md.'}
for($i=0;$i -lt $links.Count;++$i){$text+="[$($i+1)] "+$links[$i]+$nl}
$text+=$nl+$nl+"DJI 4G Desktop | Windows runtime notices"+$nl+"LLVM-MinGW 20261215 x86_64 UCRT"+$nl
foreach($file in $files){
    $text+=$nl+"---- "+[IO.Path]::GetFileName($file)+" ----"+$nl+[IO.File]::ReadAllText($file)+$nl
}
[IO.File]::WriteAllText($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputFile),$text,[Text.UTF8Encoding]::new($true))
