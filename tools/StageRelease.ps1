#requires -Version 7.0
# Offline: inspect a local WiX package and create a new two-file staging folder.
# Nothing here installs the product, talks to the modem, commits or uploads files.
[CmdletBinding()]
param(
    [string]$BuildDirectory=(Join-Path $PSScriptRoot '..\build\native'),
    [string]$DevRoot=(Join-Path $env:LOCALAPPDATA 'DJI4G-Dev')
)
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
function Assert-ReleaseMatch([string]$Left,[string]$Right){
    $a=(Get-FileHash -LiteralPath $Left -Algorithm SHA256).Hash
    $b=(Get-FileHash -LiteralPath $Right -Algorithm SHA256).Hash
    if($a -cne $b){throw "Content mismatch: $([IO.Path]::GetFileName($Right))"}
}
$project=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$bin=(Resolve-Path -LiteralPath $BuildDirectory).Path
$dark=Join-Path $DevRoot 'wix314\dark.exe'
$msi=Join-Path $bin 'DJI4G-Setup.msi'
$exe=Join-Path $bin 'DJI4G.exe'
$source=([xml](Get-Content -LiteralPath "$project\native\setup.wxs" -Raw)).Wix.Product
$version=$source.Version
if($version -notmatch '^\d+\.\d+\.\d+$' -or (Get-Item -LiteralPath $exe).VersionInfo.ProductVersion -cne $version){
    throw 'The executable version does not match native/setup.wxs.'
}
$work=Join-Path $project ("build\staging-v$version-"+[Guid]::NewGuid().ToString('N'))
$null=New-Item -Path $work -ItemType Directory
$assets=Join-Path $work 'assets'
$payload=Join-Path $work 'extracted'
$xml=Join-Path $work 'inspected.wxs'
$copy=Join-Path $work 'DJI4G-Setup.msi'
Copy-Item -LiteralPath $msi -Destination $copy
& $dark -nologo $copy -x $payload -o $xml | Out-Host
if($LASTEXITCODE){throw 'WiX dark failed to unpack the MSI.'}
[xml]$doc=Get-Content -LiteralPath $xml -Raw
$prod=$doc.Wix.Product
foreach($field in 'Name','Id','Version','UpgradeCode','Manufacturer'){
    if($source.GetAttribute($field) -ne $prod.GetAttribute($field)){throw "Unexpected MSI $field"}
}
if($prod.Package.Platform -ne 'x64' -or $prod.Package.InstallPrivileges -ne 'limited' -or
   $doc.SelectNodes('//*[local-name()="CustomAction" or local-name()="Binary" or local-name()="EmbeddedChainer"]').Count -ne 0){
    throw 'Unexpected platform, privileges or embedded actions. Review before distribution.'
}
$entries=@($doc.SelectNodes('//*[local-name()="File"]') | ForEach-Object {$_.GetAttribute('Name')} | Sort-Object)
if(($entries -join '|') -cne 'DJI4G.exe|LICENSE.txt|ThirdPartyNotices.txt|VoiceRoute.ps1'){throw 'Unexpected MSI files.'}
foreach($id in 'VoiceRoute','License','Notices'){
    $item=$doc.SelectSingleNode("//*[local-name()='File' and @Id='$id']")
    if(!$item -or $item.GetAttribute('CompanionFile') -cne 'DJI4G'){
        throw "Unversioned file $id must be upgraded with the client."
    }
}
$files=@(Get-ChildItem -LiteralPath $payload -File -Force -Recurse)
if($files.Count -ne 5){throw 'Unexpected embedded data.'}
Assert-ReleaseMatch "$payload\File\DJI4G" $exe
Assert-ReleaseMatch "$payload\File\VoiceRoute" "$project\tools\VoiceRoute.ps1"
Assert-ReleaseMatch "$payload\File\License" "$project\LICENSE"
& "$project\tools\Write-Notices.ps1" -OutputFile "$work\expected-notices.txt" -DevRoot $DevRoot
Assert-ReleaseMatch "$payload\File\Notices" "$work\expected-notices.txt"
$notices=[IO.File]::ReadAllText("$payload\File\Notices")
$credits=[IO.File]::ReadAllText("$project\docs\ACKNOWLEDGMENTS.md")
foreach($source in [regex]::Matches($credits,'\]\((https://[^)]+)\)')){
    if(!$notices.Contains($source.Groups[1].Value)){throw 'Source URL missing from the installed notices.'}
}
Assert-ReleaseMatch "$payload\Icon\Client.ico" "$project\native\client.ico"
Assert-ReleaseMatch $copy $msi
$sha=(Get-FileHash -LiteralPath $copy -Algorithm SHA256).Hash
$null=New-Item -Path $assets -ItemType Directory
Copy-Item -LiteralPath $copy -Destination $assets
Assert-ReleaseMatch "$assets\DJI4G-Setup.msi" $copy
Set-Content -LiteralPath "$assets\SHA256SUMS.txt" -Value "$sha  DJI4G-Setup.msi" -Encoding ascii
[pscustomobject]@{Version=$version;Assets=$assets;SHA256=$sha}
