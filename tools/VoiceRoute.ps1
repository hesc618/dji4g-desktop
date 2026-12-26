# Requires an already authorized QDC507. No change to USB composition or persistent radio settings.
[CmdletBinding()]
param(
    [ValidateSet('Status','Probe','Start','Renew','Stop','Cache','Import','Tools')][string]$Action='Status',
    [string]$Apk,[int]$Transport=0,[switch]$Interactive,[switch]$Client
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
    foreach($candidate in @(Find-VoiceApk)){
        try{Import-VoiceFiles $candidate;return}catch{Write-Verbose '跳过不兼容的 APK'}
    }
    throw '未找到校验通过的语音组件。请在使用引导中选择「导入本地 APK」。'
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
