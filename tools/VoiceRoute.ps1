# Requires an already authorized QDC507 ADB transport. No persistent firmware changes.
[CmdletBinding()]
param([ValidateSet('Status','Start','Stop')][string]$Action='Status',[string]$Apk,[int]$Transport=0,[switch]$Interactive)
$ErrorActionPreference='Stop'
function Format-VoiceStatus([string]$Details){
    $raw=$Details.Trim()
    if($raw -match '(?m)^UAC=0\s*$'){
        $summary='模块 USB 音频未开启。电脑能检测到声卡，通话仍可能无声。请在有备用网络时从本地 APK 启动语音桥，再检查状态。'
    }elseif($raw -match '(?m)^UAC=1\s*$' -and $raw -match '(?m)^p RUNNING\s*$' -and $raw -match '(?m)^c RUNNING\s*$'){
        $summary='模块的播放和采集通道都在运行。请在电话页选 USB 直连，用设备测试检查电脑麦克风和扬声器。实际双向声音需要通话确认。'
    }elseif($raw -match '(?m)^UAC=1\s*$'){
        $summary='模块 USB 音频已开启，尚未确认双向通道都在运行。若通话无声，请检查模块语音桥。'
    }else{
        $summary='未能判断模块音频状态。请检查模块连接和语音桥。'
    }
    $summary+[Environment]::NewLine+[Environment]::NewLine+$raw
}
function Invoke-VoiceRoute {
    $adb=Join-Path $env:LOCALAPPDATA 'Android\Sdk\platform-tools\adb.exe'
    if(!(Test-Path -LiteralPath $adb)){$adb=(Get-Command adb.exe -CommandType Application -ErrorAction Stop).Source}
    $lines=@(& $adb devices -l)
    $ids=@(foreach($line in $lines){
        if($line -match '^\(no serial number\)\s+device\s+transport_id:(\d+)\s*$'){$Matches[1]}
    })
    if(!$Transport){
        if($ids.Count -ne 1){throw '未发现唯一的无序列号模块。请核对 QDC507 已授权 ADB 接口及驱动。'}
        $Transport=[int]$ids[0]
    }
    function Invoke-Module([string]$Command){
        if($PSVersionTable.PSVersion.Major -lt 7){$Command=$Command.Replace('"','\"')}
        $reply=(& $adb -t $Transport shell "$Command && echo DJI4G_DONE" 2>&1 | Out-String).Replace("`r",'').Trim()
        if($LASTEXITCODE -ne 0 -or !$reply.EndsWith('DJI4G_DONE')){throw "模块操作失败。$reply"}
        $reply.Substring(0,$reply.Length-10).Trim()
    }
    $null=Invoke-Module 'test "$(cat /sys/class/android_usb/android0/idVendor)" = 2ca3 && test "$(cat /sys/class/android_usb/android0/idProduct)" = 4006 && test "$(uname -r)" = 3.18.44 && test "$(id -u)" = 0 && test -x /usr/bin/alsaucm_test'
    $dir='/run/dji4g-voice'
    $status='echo -n UAC=; cat /sys/class/android_usb/f_audio/audio_enable; grep "^qdc507" /proc/modules | cut -d" " -f1; for d in p c; do f=/proc/asound/card0/pcm4$d/sub0/status; if test -f "$f"; then echo "$d $(head -n1 "$f")"; fi; done; true'
    $live='cd /run/dji4g-voice && test -s bridge.pid && read p <bridge.pid && test "$(readlink /proc/$p/exe)" = /run/dji4g-voice/mavo-pcm-bridge.armv7 && grep -q "VoLTE route session active on hw:0,4" bridge.log'
    if($Action -eq 'Status'){return Invoke-Module $status}
    if($Action -eq 'Stop'){
        $null=Invoke-Module "$live && kill -TERM `$p"
        return '已通知本工具启动的语音桥退出。临时驱动会在模块重启时清除。'
    }
    if($Interactive){
        Add-Type -AssemblyName System.Windows.Forms
        $picker=New-Object Windows.Forms.OpenFileDialog
        $picker.Title='选择你信任的 DJI4G-TOOL APK。将加载临时内核驱动，可能短暂断网'
        $picker.Filter='APK|*.apk;*.apk.*|All|*.*'
        if($picker.ShowDialog() -ne 'OK'){return '已取消'}
        $Apk=$picker.FileName
    }
    if(!$Apk){throw 'Start 需要 -Apk 指向自己持有且可信的兼容 APK。'}
    $manifest=[ordered]@{
        'qdc507_aprv3.ko'='3D82D3DEC4F1E323201BBA87156DF9D41438E08314097353F2607F9117211D4A'
        'qdc507_voice.ko'='ED3821682D5309969A01C764192C83FEFF9669C61EF237C69475CD1619CF296C'
        'mavo-pcm-bridge.armv7'='88D47C15E61D1428A59C821FED804C2E6490E82859A085062F21966B58D167FC'
    }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $folder=Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString('N'))
    $null=New-Item -ItemType Directory -Path $folder
    try {
        $zip=[IO.Compression.ZipFile]::OpenRead((Resolve-Path -LiteralPath $Apk).Path)
        try{
            foreach($name in $manifest.Keys){
                $file=Join-Path $folder $name
                $entry=$zip.GetEntry("assets/voice-runtime/$name")
                if(!$entry -or $entry.Length -gt 2000000){throw "不兼容的 APK 组件 $name"}
                [IO.Compression.ZipFileExtensions]::ExtractToFile($entry,$file)
                if((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -ne $manifest[$name]){throw "组件校验失败 $name"}
            }
        }finally{$zip.Dispose()}
        $null=Invoke-Module "mkdir -p $dir && chmod 700 $dir"
        foreach($name in $manifest.Keys){
            $hash=$manifest[$name].ToLowerInvariant()
            $exists=Invoke-Module "if test -f $dir/$name; then sha256sum $dir/$name; fi; true"
            if(!$exists){
                $null=& $adb -t $Transport push (Join-Path $folder $name) "$dir/$name" 2>&1
                if($LASTEXITCODE){throw "复制失败 $name"}
            }
            $null=Invoke-Module "sha256sum $dir/$name | grep -q '^$hash '"
        }
    }finally{
        foreach($name in $manifest.Keys){Remove-Item -LiteralPath (Join-Path $folder $name) -Force -ErrorAction SilentlyContinue}
        Remove-Item -LiteralPath $folder -ErrorAction SilentlyContinue
    }
    foreach($mod in 'qdc507_aprv3','qdc507_voice'){
        $null=Invoke-Module "cd $dir && if grep -q '^$mod ' /proc/modules; then test -f $mod.loaded; else insmod ./$mod.ko && touch $mod.loaded; fi"
    }
    $null=Invoke-Module 'cd /run/dji4g-voice && chmod 700 mavo-pcm-bridge.armv7 && if test -p /run/alsaucm_test; then test -s ucm.pid && read p <ucm.pid && test "$(readlink /proc/$p/exe)" = /usr/bin/alsaucm_test; else nohup /usr/bin/alsaucm_test </dev/null >ucm.log 2>&1 & echo $! >ucm.pid; sleep 1; fi'
    Start-Sleep -Milliseconds 600
    $null=Invoke-Module 'test -p /run/alsaucm_test'
    foreach($step in 'open snd_soc_msm_9x07_Tomtom_I2S','set _verb VoLTE','set _enadev Auxpcm Rx','set _enadev Auxpcm Tx'){
        $null=Invoke-Module "cd $dir && if ! grep -q 'ACDB -> Sent VocProc Cal!' ucm.log; then echo '$step' > /run/alsaucm_test; fi"
        Start-Sleep -Milliseconds 250
    }
    Start-Sleep -Milliseconds 700
    $null=Invoke-Module "cd $dir && grep -q 'ACDB -> Sent VocProc Cal!' ucm.log"
    if((Invoke-Module "if $live; then echo active; fi; true") -ne 'active'){
        $null=Invoke-Module 'cd /run/dji4g-voice && ./mavo-pcm-bridge.armv7 --check'
        $null=Invoke-Module 'cd /run/dji4g-voice && { nohup /run/dji4g-voice/mavo-pcm-bridge.armv7 --voice-route-session --verbose </dev/null >bridge.log 2>&1 & echo $! >bridge.pid; sleep 1; }'
        Start-Sleep -Seconds 2
    }
    $null=Invoke-Module $live
    "模块语音桥已启动。请在电话页选择电脑麦克风和扬声器，实际通话后核对双向声音。"
    Invoke-Module $status
}
if($Interactive){
    Add-Type -AssemblyName System.Windows.Forms
    try{
        $result=Invoke-VoiceRoute | Out-String
        if($Action -eq 'Status'){$result=Format-VoiceStatus -Details $result}
    }catch{$result=$_.Exception.Message}
    $null=[Windows.Forms.MessageBox]::Show($result,'DJI 4G · 模块语音')
}else{Invoke-VoiceRoute}
