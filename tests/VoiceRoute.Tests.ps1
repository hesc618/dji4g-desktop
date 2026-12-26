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
$downloadRoot=Join-Path $root 'runtime\GitHub'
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
    $dup=[IO.Compression.ZipFile]::Open($testFile,'Update')
    try{
        $null=[IO.Compression.ZipFileExtensions]::CreateEntryFromFile($dup,(Join-Path $assets $files[0]),"assets/voice-runtime/$($files[0])")
    }finally{$dup.Dispose()}
    $failed=$false
    try{Import-VoiceFiles $testFile}catch{$failed=$true}
    Assert-Voice ($failed -and (Test-VoiceFiles $cache)) 'Duplicate APK entry accepted or cache damaged'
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
    # The following tests use fixture ZIPs and a fresh profile. No requests
    # leave the process, even if an existing SDK is installed on this PC.
    $withUserInfo='https://{0}@{1}/a'
    foreach($blocked in 'http://github.com/file','https://github.com.example.org/a',($withUserInfo -f 'github.com','other.test'),
            ($withUserInfo -f 'user','github.com'),'https://github.com:444/a','file:///tmp/example'){
        Assert-Voice (!(Test-VoiceSource ([uri]$blocked))) 'Unexpected redirect accepted'
    }
    foreach($allowed in 'https://github.com/example','https://release-assets.githubusercontent.com/example',
            'https://codeload.github.com/example'){
        Assert-Voice (Test-VoiceSource ([uri]$allowed)) 'GitHub source rejected'
    }
    $savedPath=$env:PATH
    $env:PATH="$env:SystemRoot\System32;$env:SystemRoot"
    $env:LOCALAPPDATA=$root
    $kit=Join-Path $root 'MissingKit'
    $script:requests=@()
    $script:problem=''
    function Find-VoiceApk {}
    function New-ExampleBytes([string]$key){
        $name=$key.Split('/')[-1]
        if($manifest.Contains($name)){return [Text.Encoding]::UTF8.GetBytes('Offline simulation '+$name)}
        return [Text.Encoding]::UTF8.GetBytes('Example file '+$key)
    }
    foreach($pins in $adbRelease,$voiceNotices){
        foreach($key in @($pins.Keys)){
            $algo=[Security.Cryptography.SHA256]::Create()
            try{$pins[$key]=[BitConverter]::ToString($algo.ComputeHash([byte[]](New-ExampleBytes $key))).Replace('-','')}
            finally{$algo.Dispose()}
        }
    }
    function Receive-VoiceArchive($Plan,[string]$Output){
        $script:requests+=$Plan.Folder
        $script:code=24
        if($script:problem -eq 'offline'){throw 'offline'}
        if($script:problem -eq 'interrupt'){
            [IO.File]::WriteAllText($Output,'incomplete')
            throw 'interrupted'
        }
        if($script:problem -eq 'cancel'){
            $script:progressView.Write(4,[int]1)
            Assert-VoiceTransfer
        }
        $zip=[IO.Compression.ZipFile]::Open($Output,'Create')
        try{
            $first=@($Plan.Files.Keys)[0]
            foreach($key in $Plan.Files.Keys){
                if($key -eq $first -and $script:problem -eq 'omit'){continue}
                $entry=$zip.CreateEntry($Plan.Prefix+$key)
                $data=[byte[]](New-ExampleBytes $key)
                if($key -eq $first -and $script:problem -eq 'changed'){$data[0]=1}
                $stream=$entry.Open()
                try{$stream.Write($data,0,$data.Length)}finally{$stream.Dispose()}
            }
            if($script:problem -eq 'duplicate'){$null=$zip.CreateEntry($Plan.Prefix+$first)}
            $null=$zip.CreateEntry($Plan.Prefix+'../../outside.txt')
            $null=$zip.CreateEntry($Plan.Prefix+'unused.exe')
        }finally{$zip.Dispose()}
        if($script:problem -ne 'archive'){$Plan.Archive=(Get-FileHash -LiteralPath $Output).Hash}
    }
    try{
        $Action='Probe'
        $failed=$false
        try{$null=Invoke-VoiceRoute}catch{$failed=$true}
        Assert-Voice ($failed -and $script:code -eq 19 -and !$script:requests.Count) 'Probe downloaded or invoked a tool'
        Assert-Voice (!(Test-Path -LiteralPath $downloadRoot)) 'Probe created an online cache'
        $Action='Prepare'
        $DownloadId=[Guid]::NewGuid().ToString('N')
        $shared=[IO.MemoryMappedFiles.MemoryMappedFile]::CreateNew("Local\DJI4G.Voice.$DownloadId",8)
        $view=$shared.CreateViewAccessor(0,8)
        try{
            foreach($problemName in 'offline','interrupt','cancel','archive','omit','duplicate','changed'){
                $script:problem=$problemName
                $expected=if($problemName -in 'offline','interrupt'){24}elseif($problemName -eq 'cancel'){27}else{25}
                $view.Write(4,[int]0)
                $failed=$false
                try{$null=Invoke-VoiceRoute}catch{$failed=$true}
                Assert-Voice ($failed -and $script:code -eq $expected) "Bad failure handling for $problemName"
                Assert-Voice (@(Get-ChildItem -LiteralPath $downloadRoot -Force).Count -eq 0) 'Failed setup left a partial package'
            }
            $script:problem=''
            $script:requests=@()
            $null=Invoke-VoiceRoute
            Assert-Voice ($script:code -eq 16 -and $view.ReadInt32(0) -eq 500) 'Prepare did not signal completion'
            Assert-Voice (($script:requests -join ',') -eq 'adb-37.0.4,mavo-0443dfda') 'Missing files were not fetched on first use'
            Assert-Voice ((Get-ChildItem -LiteralPath $downloadRoot -Recurse -File).Count -eq 11) 'ZIP entry outside whitelist'
            Assert-Voice (!(Test-Path -LiteralPath (Join-Path $root 'outside.txt'))) 'Archive entry escaped cache'
            $script:requests=@()
            $null=Invoke-VoiceRoute
            Assert-Voice (!$script:requests.Count) 'Prepared system went online again'
            $adbFolder=Get-VoicePackageFolder Adb
            $voiceFolder=Get-VoicePackageFolder Voice
            Assert-Voice ((Resolve-VoiceAdb) -eq (Join-Path $adbFolder 'adb.exe')) 'Downloaded ADB not found'
            Assert-Voice ($script:runtimePath -eq $voiceFolder) 'Downloaded voice files not found'
            [IO.File]::AppendAllText((Join-Path $voiceFolder $files[0]),'modified')
            Assert-Voice (!(Get-VoicePackageFolder Voice)) 'Modified managed voice component accepted'
            $script:problem='changed'
            $failed=$false
            try{$null=Invoke-VoiceRoute}catch{$failed=$true}
            Assert-Voice ($failed -and $script:code -eq 25 -and (Get-VoicePackageFolder Adb) -eq $adbFolder) 'Bad update damaged ADB'
            $script:requests=@()
            $script:problem=''
            $null=Invoke-VoiceRoute
            Assert-Voice (($script:requests -join ',') -eq 'mavo-0443dfda') 'Good ADB unnecessarily replaced'
            $script:requests=@()
            [IO.File]::Delete((Join-Path $adbFolder 'AdbWinUsbApi.dll'))
            $null=Invoke-VoiceRoute
            Assert-Voice (($script:requests -join ',') -eq 'adb-37.0.4') 'Good voice files unnecessarily replaced'
            Assert-Voice (@(Get-ChildItem -LiteralPath $downloadRoot).Count -eq 2) 'Unexpected temporary directories'
        }finally{$view.Dispose();$shared.Dispose()}
    }finally{$env:PATH=$savedPath;$env:LOCALAPPDATA=$previous}
    'On-demand setup, redirects, failed transfers, cancellation, archive validation, cache reuse and repairs passed.'
}finally{
    # Only this newly created GUID directory under the system temp folder belongs to the test.
    $actual=[IO.Path]::GetFullPath($root)
    $parent=[IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
    if([IO.Path]::GetDirectoryName($actual) -eq $parent -and [IO.Path]::GetFileName($actual) -match '^DJI4G-Test-[0-9a-f]{32}$'){
        Remove-Item -LiteralPath $actual -Recurse -Force
    }
}
