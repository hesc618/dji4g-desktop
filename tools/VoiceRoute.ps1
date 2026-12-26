# Requires an already authorized QDC507. No change to USB composition or persistent radio settings.
[CmdletBinding()]
param(
    [ValidateSet('Status','Probe','Start','Renew','Stop','Cache','Import','Tools','Prepare')][string]$Action='Status',
    [string]$Apk,[int]$Transport=0,[switch]$Interactive,[switch]$Client,
    [ValidatePattern('^[a-fA-F0-9]{32}$')][string]$DownloadId
)
$ErrorActionPreference='Stop'
# Win32 can inherit PowerShell 7's module search order. Use this host's
# inbox modules first in the one-shot Windows PowerShell child.
if($PSVersionTable.PSVersion.Major -le 5 -and $MyInvocation.InvocationName -ne '.'){
    $env:PSModulePath=(Join-Path $PSHOME 'Modules')+';'+$env:PSModulePath
}
$script:code=14
$cache=Join-Path $env:LOCALAPPDATA 'DJI4G\VoiceRuntime\v1'
$kit=Join-Path $PSScriptRoot 'VoiceKit'
$toolKey='HKCU:\Software\DJI4G\Desktop'
$pinnedTools=[ordered]@{
    'adb.exe'='BAE5CE98846B19CAA74A34900850CAA8B21D01976932B2AD83BAEB5DE5651AEE'
    'AdbWinApi.dll'='ED20ABFB8B423029A2278D3947C1A1235774AFD1B0E0E08405591E6F1D237A49'
    'AdbWinUsbApi.dll'='AC658211AC7991CE581F4F2EFFF86358ABDCA8EB1BC0F38D7686CBF4215F7C1F'
}
$manifest=[ordered]@{
    'qdc507_aprv3.ko'='3D82D3DEC4F1E323201BBA87156DF9D41438E08314097353F2607F9117211D4A'
    'qdc507_voice.ko'='ED3821682D5309969A01C764192C83FEFF9669C61EF237C69475CD1619CF296C'
    'mavo-pcm-bridge.armv7'='88D47C15E61D1428A59C821FED804C2E6490E82859A085062F21966B58D167FC'
}
# Only Prepare may go online. Both download plans, archive entries and hashes
# are local constants. Never fetch a remote manifest or use "latest".
$downloadRoot=Join-Path $env:LOCALAPPDATA 'DJI4G\VoiceRuntime\GitHub'
$adbRelease=[ordered]@{
    'adb.exe'='850DE62FF164027A78F23F4FF3E38B1C0B697D84B3271E72F27C345AAC02BB5A'
    'AdbWinApi.dll'='440711D973A1BEC0AA50BA6CC9092C6B20FCC9CABBD96774630EF1EAA3F93E9F'
    'AdbWinUsbApi.dll'='FBDD4B8E9646DF7C8BFBEFAE742727FEB0EC23A364C33885DE62DAB86AF902A5'
    'LICENSE.txt'='01C12035BF35AF37241298DC7AD538EB2A07E5C940437BC6876FEEAA9D1951D0'
}
$mavoRevision='0443dfdaf8aec086fd76ba2ee9152fd908114524'
$voiceNotices=[ordered]@{
    'LICENSE'='70C3764904C2032C3F420A610EDC47CB7408CE2BBE1A70B34490AF62575B9BFB'
    'THIRD_PARTY_NOTICES.md'='E205FA7E06BA1DC86F27C7FCF9DD16DA16ED8B2C5C72EE687CB5025870D655CD'
    'Resources/ModuleVoice/COPYING-GPL-2.0'='AF8067302947C01FD9EEE72BEFA54C7E3EF8A48FECDE7FD71277F2290B2BF0F7'
    'Resources/ModuleVoice/MODULE-REPORT.md'='FB9D58336BCFDAD8938D7833C113A815C2153D9A04564EB73CDDABEA737F8BE2'
}
$script:progressView=$null
$script:downloadClock=$null
function Get-VoicePackage([ValidateSet('Adb','Voice')][string]$Type){
    if($Type -eq 'Adb'){
        return @{
            Url='https://github.com/Genymobile/scrcpy/releases/download/v5.2/scrcpy-win64-v5.2.zip'
            Archive='F5F70ED1F7FA09577F1B6D79743623BFD52F325C5E4D3C37EEC6771D8234E0FA'
            Prefix='scrcpy-win64-v5.2/';Files=$adbRelease;Folder='adb-37.0.4'
            Phase=100;Size=11573683;Limit=16MB;EntryLimit=10MB
        }
    }
    # Codeload may recompress archives. Pin the commit and each extracted file.
    $files=[ordered]@{}
    foreach($name in $manifest.Keys){$files["Resources/ModuleVoice/$name"]=$manifest[$name]}
    foreach($name in $voiceNotices.Keys){$files[$name]=$voiceNotices[$name]}
    return @{
        Url="https://codeload.github.com/moluncn/mavo/zip/$mavoRevision"
        Archive='';Prefix="mavo-$mavoRevision/";Files=$files;Folder='mavo-0443dfda'
        Phase=300;Size=2194198;Limit=4MB;EntryLimit=2MB
    }
}

function Test-FileSet([string]$Folder,$Digests,[long]$Limit){
    foreach($name in $Digests.Keys){
        $path=Join-Path $Folder $name
        if(!(Test-Path -LiteralPath $path -PathType Leaf) -or (Get-Item -LiteralPath $path).Length -gt $Limit){return $false}
        $file=[IO.File]::OpenRead($path)
        try{
            $algorithm=[Security.Cryptography.SHA256]::Create()
            try{$hash=[BitConverter]::ToString($algorithm.ComputeHash($file)).Replace('-','')}
            finally{$algorithm.Dispose()}
        }finally{$file.Dispose()}
        if($hash -ne $Digests[$name]){return $false}
    }
    return $true
}
function Test-VoiceFiles([string]$Folder){
    Test-FileSet $Folder $manifest 2000000
}
function Test-VoicePackage($Plan,[string]$Folder){
    if(![IO.Directory]::Exists($Folder)){return $false}
    try{
        $names=[ordered]@{}
        foreach($entry in $Plan.Files.Keys){$names[$entry.Split('/')[-1]]=$Plan.Files[$entry]}
        if([IO.Directory]::GetFileSystemEntries($Folder).Length -ne $names.Count){return $false}
        return Test-FileSet $Folder $names $Plan.EntryLimit
    }catch{return $false}
}
function Get-VoicePackageFolder([string]$Type){
    $plan=Get-VoicePackage $Type
    $path=Join-Path $downloadRoot $plan.Folder
    if(Test-VoicePackage $plan $path){return $path}
}
function Test-PlatformTools([string]$Folder,[switch]$PinnedOnly){
    if(!$Folder -or $Folder -notmatch '^[A-Za-z]:\\'){return $false}
    try{
        if(Test-FileSet $Folder $pinnedTools 50000000){return $true}
        if($PinnedOnly){return $false}
        # Also accept other intact, vendor-signed official Windows releases.
        foreach($name in $pinnedTools.Keys){
            $s=Get-AuthenticodeSignature -LiteralPath (Join-Path $Folder $name) -ErrorAction Stop
            if($s.Status -ne 'Valid' -or $s.SignerCertificate.GetNameInfo('SimpleName',$false) -cne 'Google LLC'){return $false}
        }
        return $true
    }catch{return $false}
}
function Resolve-VoiceAdb {
    $saved=$null
    try{$saved=Get-ItemPropertyValue -LiteralPath $toolKey -Name 'PlatformToolsDir' -ErrorAction Stop}catch{}
    $sdk=Join-Path $env:LOCALAPPDATA 'Android\Sdk\platform-tools'
    foreach($folder in @($saved,$sdk)){
        if(Test-PlatformTools $folder){return (Join-Path $folder 'adb.exe')}
    }
    if(Test-PlatformTools $kit -PinnedOnly){return (Join-Path $kit 'adb.exe')}
    $managed=Get-VoicePackageFolder Adb
    if($managed){return (Join-Path $managed 'adb.exe')}
    $cmd=Get-Command adb.exe -CommandType Application -ErrorAction SilentlyContinue
    if($cmd -and (Test-PlatformTools (Split-Path -Parent $cmd.Source))){return $cmd.Source}
    throw '没有找到有效的 Android SDK Platform-Tools。请从使用引导选择官方 adb.exe。'
}
function Select-VoiceTools {
    Add-Type -AssemblyName System.Windows.Forms
    $picker=New-Object Windows.Forms.OpenFileDialog
    try{
        $picker.Title='在已解压的 platform-tools 文件夹中选择 adb.exe'
        $picker.Filter='Android Platform-Tools|adb.exe'
        $picker.RestoreDirectory=$true
        if($picker.ShowDialog() -ne 'OK'){return $false}
        $folder=Split-Path -Parent $picker.FileName
        if(!(Test-PlatformTools $folder)){throw '连接工具不完整或签名无法验证。'}
        if(!(Test-Path -LiteralPath $toolKey)){$null=New-Item -Path $toolKey -Force}
        $null=New-ItemProperty -LiteralPath $toolKey -Name 'PlatformToolsDir' -PropertyType String -Value $folder -Force
        return $true
    }finally{$picker.Dispose()}
}
function Import-VoiceFiles([string]$Path){
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $root=Split-Path -Parent $cache
    $null=[IO.Directory]::CreateDirectory($root)
    $stage=Join-Path $root ([Guid]::NewGuid().ToString('N'))
    $null=[IO.Directory]::CreateDirectory($stage)
    try{
        $zip=[IO.Compression.ZipFile]::OpenRead((Resolve-Path -LiteralPath $Path).Path)
        try{
            foreach($name in $manifest.Keys){
                $entry=$zip.GetEntry("assets/voice-runtime/$name")
                if(!$entry -or $entry.Length -lt 1 -or $entry.Length -gt 2000000){throw "不兼容的 APK 组件 $name"}
                [IO.Compression.ZipFileExtensions]::ExtractToFile($entry,(Join-Path $stage $name))
            }
        }finally{$zip.Dispose()}
        if(!(Test-VoiceFiles $stage)){throw '组件校验未通过，已保留原缓存。'}
        $null=[IO.Directory]::CreateDirectory($cache)
        foreach($name in $manifest.Keys){
            $source=Join-Path $stage $name
            $to=Join-Path $cache $name
            if([IO.File]::Exists($to)){[IO.File]::Replace($source,$to,[NullString]::Value)}
            else{[IO.File]::Move($source,$to)}
        }
        if(!(Test-VoiceFiles $cache)){throw '本机语音组件保存失败。'}
    }finally{
        foreach($name in $manifest.Keys){
            $tmp=Join-Path $stage $name
            if([IO.File]::Exists($tmp)){[IO.File]::Delete($tmp)}
        }
        if([IO.Directory]::Exists($stage)){[IO.Directory]::Delete($stage)}
    }
}
function Find-VoiceApk {
    $downloads=Join-Path $env:USERPROFILE 'Downloads'
    try{
        $key='HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\User Shell Folders'
        $known=Get-ItemPropertyValue -LiteralPath $key -Name '{374DE290-123F-4565-9164-39C4925E467B}' -ErrorAction Stop
        if($known){$downloads=[Environment]::ExpandEnvironmentVariables($known)}
    }catch{}
    foreach($root in @($downloads,$PSScriptRoot)){
        if(!$root -or !(Test-Path -LiteralPath $root -PathType Container)){continue}
        Get-ChildItem -LiteralPath $root -Filter 'DJI4G-TOOL*.apk*' -File -ErrorAction SilentlyContinue |
            Where-Object {$_.Name -match '^DJI4G-TOOL(?:[ ._()-][^\\/]*)?\.apk(?:\.\d+)?$'} |
            Sort-Object LastWriteTime -Descending | Select-Object -First 8 -ExpandProperty FullName
    }
}
function Resolve-VoiceFiles([string]$Source){
    $script:runtimePath=$cache
    if($Source){Import-VoiceFiles $Source;return}
    if(Test-VoiceFiles $kit){$script:runtimePath=$kit;return}
    if(Test-VoiceFiles $cache){return}
    $managed=Get-VoicePackageFolder Voice
    if($managed){$script:runtimePath=$managed;return}
    foreach($candidate in @(Find-VoiceApk)){
        try{Import-VoiceFiles $candidate;return}catch{Write-Verbose '跳过不兼容的 APK'}
    }
    throw '缺少语音组件。请在使用引导中选择「一键启用通话」。'
}
function Assert-VoiceTransfer {
    if($script:progressView -and $script:progressView.ReadInt32(4) -ne 0){
        $script:code=27
        throw '已取消准备通话。'
    }
    if($script:downloadClock -and $script:downloadClock.Elapsed.TotalSeconds -gt 180){
        $script:code=24
        throw '连接 GitHub 超时。'
    }
}
function Set-VoiceProgress([int]$Value){
    Assert-VoiceTransfer
    if($script:progressView){$script:progressView.Write(0,$Value)}
}
function Test-VoiceSource([Uri]$Address){
    return $Address.IsAbsoluteUri -and $Address.Scheme -eq 'https' -and
        $Address.IsDefaultPort -and !$Address.UserInfo -and
        $Address.Host -in @('github.com','codeload.github.com','release-assets.githubusercontent.com','objects.githubusercontent.com')
}
function Wait-VoiceTransfer($Task){
    while(!$Task.Wait(200)){Assert-VoiceTransfer}
    Assert-VoiceTransfer
    return $Task.GetAwaiter().GetResult()
}
function Receive-VoiceArchive($Plan,[string]$Output){
    $script:code=24
    [Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12
    [Uri]$url=$Plan.Url
    # Do not pass any credentials or report back local device information.
    for($redirects=0;$redirects -lt 5;++$redirects){
        Assert-VoiceTransfer
        if(!(Test-VoiceSource $url)){throw '下载地址不属于允许的 GitHub 服务。'}
        $request=[Net.HttpWebRequest]::CreateHttp($url)
        $request.UserAgent='DJI4G-Desktop'
        $request.AllowAutoRedirect=$false
        $request.UseDefaultCredentials=$false
        $request.ReadWriteTimeout=20000
        $request.Timeout=20000
        $response=$null
        try{
            $response=Wait-VoiceTransfer ($request.GetResponseAsync())
            if([int]$response.StatusCode -in 301,302,303,307,308){
                $next=$response.Headers['Location']
                if(!$next){throw '无效的 GitHub 重定向。'}
                $url=[Uri]::new($url,$next)
                continue
            }
            if([int]$response.StatusCode -ne 200){throw '无法从 GitHub 下载组件。'}
            $length=$response.ContentLength
            if($length -gt $Plan.Limit -or $length -eq 0){
                $script:code=25
                throw '下载文件大小不符合预期。'
            }
            $stream=$response.GetResponseStream()
            try{
                $script:code=26
                $file=[IO.File]::Open($Output,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None)
                try{
                    $bytes=New-Object byte[] 65536
                    $total=0
                    $expected=if($length -gt 0){$length}else{$Plan.Size}
                    while($true){
                        $script:code=24
                        $n=Wait-VoiceTransfer ($stream.ReadAsync($bytes,0,$bytes.Length))
                        if(!$n){break}
                        $total+=$n
                        if($total -gt $Plan.Limit){$script:code=25;throw '文件超过下载上限。'}
                        $script:code=26
                        $file.Write($bytes,0,$n)
                        Set-VoiceProgress ($Plan.Phase+[Math]::Min(99,[int](100*$total/$expected)))
                    }
                    if(!$total -or ($length -ge 0 -and $length -ne $total)){throw '下载中断。'}
                }finally{$file.Dispose()}
            }finally{$stream.Dispose()}
            return
        }finally{
            $request.Abort()
            if($response){$response.Dispose()}
        }
    }
    throw 'GitHub 重定向过多。'
}
function Expand-VoiceArchive($Plan,[string]$Archive,[string]$Folder){
    $script:code=25
    $file=Get-Item -LiteralPath $Archive
    if(!$file.Length -or $file.Length -gt $Plan.Limit){throw '无效的压缩包大小。'}
    if($Plan.Archive -and !(Test-FileSet $file.DirectoryName @{$file.Name=$Plan.Archive} $Plan.Limit)){
        throw '连接工具压缩包校验失败。'
    }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zip=[IO.Compression.ZipFile]::OpenRead($Archive)
    try{
        $chosen=@{}
        foreach($entry in $zip.Entries){
            if(!$entry.FullName.StartsWith($Plan.Prefix,[StringComparison]::Ordinal)){continue}
            $key=$entry.FullName.Substring($Plan.Prefix.Length)
            if($key -cnotin $Plan.Files.Keys){continue}
            if($chosen.ContainsKey($key) -or $entry.Length -le 0 -or $entry.Length -gt $Plan.EntryLimit){
                throw '组件重复或大小不符。'
            }
            $chosen[$key]=$entry
        }
        if($chosen.Count -ne $Plan.Files.Count){throw '缺少所需文件。'}
        foreach($key in $Plan.Files.Keys){
            Assert-VoiceTransfer
            # Paths come only from our fixed manifest. Never expand the archive tree.
            $name=$key.Split('/')[-1]
            if($name -notmatch '^[A-Za-z0-9_-][A-Za-z0-9_.-]+$'){throw '无效组件名。'}
            $inputStream=$chosen[$key].Open()
            try{
                $dest=[IO.File]::Open((Join-Path $Folder $name),[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None)
                try{
                    $buf=New-Object byte[] 65536
                    while(($n=$inputStream.Read($buf,0,$buf.Length)) -gt 0){
                        if($dest.Length+$n -gt $Plan.EntryLimit){throw '组件超过大小限制。'}
                        $dest.Write($buf,0,$n)
                    }
                }finally{$dest.Dispose()}
            }finally{$inputStream.Dispose()}
        }
    }finally{$zip.Dispose()}
    if(!(Test-VoicePackage $Plan $Folder)){throw '下载文件未通过校验。'}
}
function Clear-VoiceStage($Plan,[string]$Folder){
    if(![IO.Directory]::Exists($Folder)){return}
    $p=[IO.Path]::GetFullPath($Folder)
    if([IO.Path]::GetDirectoryName($p) -ne [IO.Path]::GetFullPath($downloadRoot) -or
       [IO.Path]::GetFileName($p) -notmatch '^(incoming|previous)-[a-f0-9]{32}$' -or
       ([IO.File]::GetAttributes($p) -band [IO.FileAttributes]::ReparsePoint)){return}
    $allowed=@($Plan.Files.Keys|ForEach-Object {$_.Split('/')[-1]})
    $list=[IO.Directory]::GetFileSystemEntries($p)
    foreach($path in $list){
        if([IO.Path]::GetFileName($path) -cnotin $allowed -or
           ([IO.File]::GetAttributes($path) -band ([IO.FileAttributes]::Directory -bor [IO.FileAttributes]::ReparsePoint))){return}
    }
    foreach($path in $list){[IO.File]::Delete($path)}
    [IO.Directory]::Delete($p)
}
function Install-VoicePackage([string]$Type){
    $plan=Get-VoicePackage $Type
    $script:code=26
    $target=Join-Path $downloadRoot $plan.Folder
    if(Test-VoicePackage $plan $target){return}
    $id=[Guid]::NewGuid().ToString('N')
    $stage=Join-Path $downloadRoot "incoming-$id"
    $old=Join-Path $downloadRoot "previous-$id"
    $archive=Join-Path $downloadRoot "$id.zip"
    $null=[IO.Directory]::CreateDirectory($stage)
    try{
        Set-VoiceProgress $plan.Phase
        Receive-VoiceArchive $plan $archive
        Set-VoiceProgress ($plan.Phase+100)
        Expand-VoiceArchive $plan $archive $stage
        Assert-VoiceTransfer
        $script:code=26
        if([IO.Directory]::Exists($target)){
            if(Test-VoicePackage $plan $target){return}
            [IO.Directory]::Move($target,$old)
        }
        try{
            [IO.Directory]::Move($stage,$target)
            if(!(Test-VoicePackage $plan $target)){throw '缓存复核失败。'}
        }catch{
            if([IO.Directory]::Exists($target) -and ![IO.Directory]::Exists($stage)){[IO.Directory]::Move($target,$stage)}
            if([IO.Directory]::Exists($old) -and ![IO.Directory]::Exists($target)){[IO.Directory]::Move($old,$target)}
            throw
        }
        Clear-VoiceStage $plan $old
    }finally{
        if([IO.File]::Exists($archive)){[IO.File]::Delete($archive)}
        Clear-VoiceStage $plan $stage
    }
}
function Initialize-VoicePackages {
    # Cache only. No adb calls, USB changes, registry opt-in or module writes here.
    $map=$null
    $script:downloadClock=[Diagnostics.Stopwatch]::StartNew()
    $script:code=26
    try{
        if($DownloadId){
            $map=[IO.MemoryMappedFiles.MemoryMappedFile]::OpenExisting("Local\DJI4G.Voice.$DownloadId")
            $script:progressView=$map.CreateViewAccessor(0,8)
        }
        Set-VoiceProgress 1
        try{$null=Resolve-VoiceAdb}catch{Install-VoicePackage Adb}
        Assert-VoiceTransfer
        try{Resolve-VoiceFiles ''}catch{Install-VoicePackage Voice}
        Set-VoiceProgress 500
        $script:code=25
        $null=Resolve-VoiceAdb
        Resolve-VoiceFiles ''
        Assert-VoiceTransfer
        $script:code=16
        return '通话组件已就绪。'
    }finally{
        if($script:progressView){$script:progressView.Dispose();$script:progressView=$null}
        if($map){$map.Dispose()}
        $script:downloadClock=$null
    }
}
function Select-VoiceApk {
    Add-Type -AssemblyName System.Windows.Forms
    $picker=New-Object Windows.Forms.OpenFileDialog
    try{
        $picker.Title='导入一次即可。仅缓存通过校验的三个语音组件。'
        $picker.Filter='APK|*.apk;*.apk.*|All|*.*'
        $picker.RestoreDirectory=$true
        if($picker.ShowDialog() -eq 'OK'){return $picker.FileName}
    }finally{$picker.Dispose()}
}
function Get-VoiceState([string]$Details){
    $enabled=$Details -match '(?m)^UAC=1\s*$'
    $playing=$Details -match '(?m)^p\s+(?:state:\s*)?RUNNING\s*$'
    $capturing=$Details -match '(?m)^c\s+(?:state:\s*)?RUNNING\s*$'
    $owned=$Details -match '(?m)^OWNED=1\s*$'
    $active=$Details -match '(?m)^LIVE=1\s*$'
    $ready=$enabled -and $playing -and $capturing -and (!$owned -or $active)
    [PSCustomObject]@{Enabled=$enabled;Play=$playing;Capture=$capturing;Owned=$owned;Live=$active;Ready=$ready}
}
function Format-VoiceStatus([string]$Details){
    $s=Get-VoiceState $Details
    if($s.Ready){
        $summary='模块 USB 音频、播放和采集均已就绪。请选择 USB 直连。实际双向声音需在通话时确认。'
    }elseif(!$s.Enabled){
        $summary='模块 USB 音频未开启。请在电话页检查自动启动或选择「立即启动」。'
    }else{
        $summary='模块通道不完整，请检查语音桥。'
    }
    $summary+[Environment]::NewLine+[Environment]::NewLine+$Details.Trim()
}
function Invoke-VoiceRoute {
    if($Action -eq 'Prepare'){return Initialize-VoicePackages}
    if($Action -eq 'Tools'){
        $script:code=23
        if(!(Select-VoiceTools)){$script:code=18;return '已取消'}
        $script:code=16
        return '连接工具已验证，无需修改系统环境变量。'
    }
    if($Action -in 'Cache','Import'){
        $script:code=12
        if($Action -eq 'Import' -and !$Apk){
            $Apk=Select-VoiceApk
            if(!$Apk){$script:code=18;return '已取消'}
        }
        Resolve-VoiceFiles $Apk
        $script:code=16
        return '语音组件已校验并保存在本机，后续启动无需再选择 APK。'
    }
    $script:code=19
    $adb=Resolve-VoiceAdb
    $script:code=11
    $lines=@(& $adb devices -l)
    $ids=@(foreach($line in $lines){
        if($line -match '^\(no serial number\)\s+device\s+transport_id:(\d+)\s*$'){$Matches[1]}
    })
    if(!$Transport){
        if($ids.Count -ne 1){throw '未发现唯一的无序列号模块。请核对 QDC507 已授权 ADB 接口及驱动。'}
        $Transport=[int]$ids[0]
    }
    if("$Transport" -notin $ids){throw '没有匹配的模块连接。'}
    function Invoke-Module([string]$Command){
        if($PSVersionTable.PSVersion.Major -lt 7){$Command=$Command.Replace('"','\"')}
        $reply=(& $adb -t $Transport shell "$Command && echo DJI4G_DONE" 2>&1 | Out-String).Replace("`r",'').Trim()
        if($LASTEXITCODE -ne 0 -or !$reply.EndsWith('DJI4G_DONE')){throw "模块操作失败。$reply"}
        $reply.Substring(0,$reply.Length-10).Trim()
    }
    $null=Invoke-Module 'test "$(cat /sys/class/android_usb/android0/idVendor)" = 2ca3 && test "$(cat /sys/class/android_usb/android0/idProduct)" = 4006 && test "$(uname -r)" = 3.18.44 && test "$(id -u)" = 0 && test -x /usr/bin/alsaucm_test'
    $dir='/run/dji4g-voice'
    # Only our pid file together with the executable path proves ownership. Never kill by name.
    $owned='test -d /run/dji4g-voice && cd /run/dji4g-voice && test -s bridge.pid && read p <bridge.pid && test "$(readlink /proc/$p/exe)" = /run/dji4g-voice/mavo-pcm-bridge.armv7'
    $status='echo -n UAC=; cat /sys/class/android_usb/f_audio/audio_enable; grep "^qdc507" /proc/modules | cut -d" " -f1; for d in p c; do f=/proc/asound/card0/pcm4$d/sub0/status; if test -f "$f"; then echo "$d $(head -n1 "$f")"; fi; done; if '+$owned+'; then echo OWNED=1; if grep -q "VoLTE route session active on hw:0,4" bridge.log; then echo LIVE=1; fi; fi; true'
    $details=Invoke-Module $status
    $state=Get-VoiceState $details
    $script:code=0
    if($Action -eq 'Status'){return $details}
    $script:code=13
    if($Action -eq 'Stop'){
        if(!$state.Owned){throw '未找到由本工具启动的语音桥，未操作其他应用。'}
    }elseif($state.Ready -and (!$state.Owned -or $Action -ne 'Renew')){
        # A bridge started by a different PC does not mean this PC can
        # renew a call. Check its runtime before advertising readiness.
        if($state.Owned -and $Action -eq 'Probe'){
            $script:code=12
            Resolve-VoiceFiles $Apk
        }
        $script:code=if($state.Owned){0}else{20}
        return '语音通道已就绪，复用现有会话。'
    }elseif(!$state.Owned -and ($state.Play -or $state.Capture)){
        throw '其他应用正在使用模块语音通道。'
    }else{
        $script:code=12
        Resolve-VoiceFiles $Apk
        if($Action -eq 'Probe'){$script:code=10;return '可自动启动语音桥。'}
    }
    $script:code=14
    if($state.Owned){
        $null=Invoke-Module ($owned+' && kill -TERM $p && { n=0; while test "$n" -lt 30 && test "$(readlink /proc/$p/exe)" = /run/dji4g-voice/mavo-pcm-bridge.armv7; do sleep 0.1; n=$((n+1)); done; test "$n" -lt 30; }')
        if($Action -eq 'Stop'){$script:code=17;return '已停止本工具的语音桥，临时驱动保留至断电。'}
    }
    $calibrated='test -p /run/alsaucm_test && test -s ucm.pid && read u <ucm.pid && test "$(readlink /proc/$u/exe)" = /usr/bin/alsaucm_test && grep -q "ACDB -> Sent VocProc Cal!" ucm.log'
    # Re-open the D4 session on each connected call. Do not reload drivers or recalibrate a live service.
    $hot=$state.Owned -and $state.Live -and ((Invoke-Module "cd $dir && if $calibrated; then echo ok; fi; true") -eq 'ok')
    if(!$hot){
        $null=Invoke-Module "mkdir -p $dir && chmod 700 $dir"
        foreach($name in $manifest.Keys){
            $hash=$manifest[$name].ToLowerInvariant()
            $exists=Invoke-Module "if test -f $dir/$name; then sha256sum $dir/$name; fi; true"
            if(!$exists){
                $null=& $adb -t $Transport push (Join-Path $script:runtimePath $name) "$dir/$name" 2>&1
                if($LASTEXITCODE){throw "复制失败 $name"}
            }
            $null=Invoke-Module "sha256sum $dir/$name | grep -q '^$hash '"
        }
        foreach($mod in 'qdc507_aprv3','qdc507_voice'){
            $null=Invoke-Module "cd $dir && if grep -q '^$mod ' /proc/modules; then test -f $mod.loaded; else insmod ./$mod.ko && touch $mod.loaded; fi"
        }
        $null=Invoke-Module 'cd /run/dji4g-voice && chmod 700 mavo-pcm-bridge.armv7 && if test -p /run/alsaucm_test; then test -s ucm.pid && read p <ucm.pid && test "$(readlink /proc/$p/exe)" = /usr/bin/alsaucm_test; else nohup /usr/bin/alsaucm_test </dev/null >ucm.log 2>&1 & echo $! >ucm.pid; sleep 1; fi'
        Start-Sleep -Milliseconds 600
        $null=Invoke-Module 'test -p /run/alsaucm_test'
        if((Invoke-Module "cd $dir && if $calibrated; then echo ok; fi; true") -ne 'ok'){
            foreach($step in 'open snd_soc_msm_9x07_Tomtom_I2S','set _verb VoLTE','set _enadev Auxpcm Rx','set _enadev Auxpcm Tx'){
                $null=Invoke-Module "echo '$step' > /run/alsaucm_test"
                Start-Sleep -Milliseconds 180
            }
            $null=Invoke-Module ('cd /run/dji4g-voice && { n=0; while test "$n" -lt 60 && ! grep -q "ACDB -> Sent VocProc Cal!" ucm.log; do sleep 0.1; n=$((n+1)); done; } && '+$calibrated)
        }
        $null=Invoke-Module 'cd /run/dji4g-voice && ./mavo-pcm-bridge.armv7 --check'
    }
    $hash=$manifest['mavo-pcm-bridge.armv7'].ToLowerInvariant()
    $null=Invoke-Module ("cd $dir && sha256sum mavo-pcm-bridge.armv7 | grep -q '^$hash ' && "+'{ nohup /run/dji4g-voice/mavo-pcm-bridge.armv7 --voice-route-session --verbose </dev/null >bridge.log 2>&1 & echo $! >bridge.pid; sleep 0.4; }')
    for($try=0;$try -lt 14;$try++){
        Start-Sleep -Milliseconds 180
        $state=Get-VoiceState (Invoke-Module $status)
        if($state.Ready -and $state.Owned){$script:code=0;return '模块语音桥已启用，播放与采集均已运行。'}
    }
    throw '语音桥尚未进入双向运行状态，请重新检测。'
}
if($MyInvocation.InvocationName -eq '.'){return}
$guard=New-Object Threading.Mutex($false,'Local\DJI4G.VoiceRoute.2')
$locked=$false
try{
    try{$locked=$guard.WaitOne(0)}catch [Threading.AbandonedMutexException]{$locked=$true}
    if(!$locked){$script:code=15;throw '另一个语音操作正在进行。'}
    $result=Invoke-VoiceRoute | Out-String
    if($Action -eq 'Status' -and $Interactive){$result=Format-VoiceStatus $result}
}catch{
    $result=$_.Exception.Message
    if(!$Client -and !$Interactive){throw}
}finally{
    if($locked){$guard.ReleaseMutex()}
    $guard.Dispose()
}
if($Client){exit $script:code}
if($Interactive){
    Add-Type -AssemblyName System.Windows.Forms
    $null=[Windows.Forms.MessageBox]::Show($result,'DJI 4G · 模块语音')
}else{$result.Trim()}
