# Standalone offline tests. Never invoke adb, import the user's APK or touch the real cache.
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot '..\tools\VoiceRoute.ps1')
function Assert-Voice([bool]$pass,[string]$message){if(!$pass){throw $message}}
$details="UAC=1{n}p state: RUNNING{n}c state: RUNNING{n}OWNED=1{n}LIVE=1".Replace('{n}',[Environment]::NewLine)
Assert-Voice (Get-VoiceState $details).Ready 'Expected an active managed session'
Assert-Voice (Get-VoiceState $details.Replace('state: ','')).Ready 'Legacy state markers'
foreach($field in 'UAC=1','p state: RUNNING','c state: RUNNING','LIVE=1'){
    Assert-Voice (!(Get-VoiceState $details.Replace($field,'')).Ready) "Incomplete state accepted $field"
}
$foreign=Get-VoiceState $details.Replace('OWNED=1','').Replace('LIVE=1','')
Assert-Voice ($foreign.Ready -and !$foreign.Owned) 'Preserve external route'
Assert-Voice (!(Get-VoiceState '').Ready) 'No output means not ready'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$root=Join-Path ([IO.Path]::GetTempPath()) ('DJI4G-Test-'+[Guid]::NewGuid().ToString('N'))
$cache=Join-Path $root 'runtime\v1'
$kit=Join-Path $root 'VoiceKit'
$toolKey='HKCU:\Software\DJI4G-Test-'+[Guid]::NewGuid().ToString('N')
$apkFolder=Join-Path $root 'mock'
$assets=Join-Path $apkFolder 'assets\voice-runtime'
$null=[IO.Directory]::CreateDirectory($assets)
$testFile=Join-Path $root 'DJI4G-TOOL.apk.1'
$bad=Join-Path $root 'invalid.apk'
function New-MockVoiceApk([string]$Path){
    $zip=[IO.Compression.ZipFile]::Open($Path,'Create')
    try{
        foreach($name in $manifest.Keys){
            $null=[IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,(Join-Path $assets $name),"assets/voice-runtime/$name")
        }
    }finally{$zip.Dispose()}
}
try{
    $files=@($manifest.Keys)
    $helperSource=[IO.File]::ReadAllText((Resolve-Path (Join-Path $PSScriptRoot '..\tools\VoiceRoute.ps1')).Path)
    foreach($name in $files){
        $f=Join-Path $assets $name
        [IO.File]::WriteAllText($f,('Offline simulation '+$name))
        $original=$manifest[$name]
        $manifest[$name]=(Get-FileHash -LiteralPath $f -Algorithm SHA256).Hash
        $helperSource=$helperSource.Replace($original,$manifest[$name])
    }
    New-MockVoiceApk $testFile
    # Run only Cache against synthetic assets, just like an isolated Win32 process.
    # The test copy and its fake user profile never touch the actual client or ADB.
    $fixture=Join-Path $root 'Voice Route.ps1'
    [IO.File]::WriteAllText($fixture,$helperSource,[Text.UTF8Encoding]::new($true))
    $psi=New-Object Diagnostics.ProcessStartInfo
    $psi.FileName=Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
    $psi.UseShellExecute=$false
    $psi.CreateNoWindow=$true
    $psi.EnvironmentVariables['LOCALAPPDATA']=$root
    $psi.EnvironmentVariables['PSModulePath']=Join-Path $root 'NoModules'
    $psi.Arguments='-NoLogo -NoProfile -ExecutionPolicy RemoteSigned -WindowStyle Hidden -File "'+$fixture+'" -Client -Action Cache -Apk "'+$testFile+'"'
    $child=[Diagnostics.Process]::Start($psi)
    try{
        if(!$child.WaitForExit(15000)){$child.Kill();throw 'Hidden helper timed out'}
        Assert-Voice ($child.ExitCode -eq 16) 'Hidden voice helper could not verify the synthetic APK'
        Assert-Voice (Test-VoiceFiles (Join-Path $root 'DJI4G\VoiceRuntime\v1')) 'Hidden helper did not populate cache'
    }finally{$child.Dispose()}
    function Find-VoiceApk {return $testFile}
    Resolve-VoiceFiles ''
    Assert-Voice (Test-VoiceFiles $cache) 'Auto-discovery did not extract verified cache'
    Import-VoiceFiles $testFile
    [IO.File]::Delete($testFile)
    Resolve-VoiceFiles ''
    Assert-Voice (Test-VoiceFiles $cache) 'Cannot use cached components after moving the APK'
    [IO.File]::AppendAllText((Join-Path $assets $files[1]),'modified')
    New-MockVoiceApk $bad
    $failed=$false
    try{Import-VoiceFiles $bad}catch{$failed=$true}
    Assert-Voice ($failed -and (Test-VoiceFiles $cache)) 'Cache damaged by incompatible import'
    [IO.File]::Delete((Join-Path $cache $files[2]))
    Assert-Voice (!(Test-VoiceFiles $cache)) 'Incomplete cache accepted'
    $null=[IO.Directory]::CreateDirectory($kit)
    foreach($name in $files){
        [IO.File]::WriteAllText((Join-Path $kit $name),('Offline simulation '+$name))
    }
    Resolve-VoiceFiles ''
    Assert-Voice ($script:runtimePath -eq $kit) 'Offline kit not selected'
    Assert-Voice (!(Test-VoiceFiles $cache)) 'Read-only kit changed the local cache'
    foreach($name in @($pinnedTools.Keys)){
        $path=Join-Path $kit $name
        [IO.File]::WriteAllText($path,('Mock platform tool '+$name))
        $pinnedTools[$name]=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
    }
    Assert-Voice (Test-PlatformTools $kit -PinnedOnly) 'Verified offline tool set missing'
    $previous=$env:LOCALAPPDATA
    try{
        $env:LOCALAPPDATA=$root
        Assert-Voice ((Resolve-VoiceAdb) -eq (Join-Path $kit 'adb.exe')) 'Offline adb discovery failed'
    }finally{$env:LOCALAPPDATA=$previous}
    [IO.File]::AppendAllText((Join-Path $kit 'AdbWinApi.dll'),'tamper')
    Assert-Voice (!(Test-PlatformTools $kit -PinnedOnly)) 'Modified platform tool accepted'
    Assert-Voice (!(Test-PlatformTools $kit)) 'Unsigned tool accepted as an official release'
    [IO.File]::Delete((Join-Path $kit $files[0]))
    $failed=$false
    try{Resolve-VoiceFiles ''}catch{$failed=$true}
    Assert-Voice $failed 'Incomplete kit accepted'
    'Voice helper state, discovery, offline kit, replacement, signature and integrity checks passed.'
}finally{
    # Only this newly created GUID directory under the system temp folder belongs to the test.
    $actual=[IO.Path]::GetFullPath($root)
    $parent=[IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
    if([IO.Path]::GetDirectoryName($actual) -eq $parent -and [IO.Path]::GetFileName($actual) -match '^DJI4G-Test-[0-9a-f]{32}$'){
        Remove-Item -LiteralPath $actual -Recurse -Force
    }
}
