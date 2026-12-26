#requires -Version 7.0
# Read only the Git index and optionally reachable history. Do not print the
# matching text. A manual review of images and any flags is still required.
[CmdletBinding()]
param([switch]$History)
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
$root=Split-Path -Parent $PSScriptRoot
Push-Location -LiteralPath $root
try{
    $allowed='^(?:\.gitignore|\.gitattributes|LICENSE|(?:README|SECURITY|CONTRIBUTING|CHANGELOG)\.md|\.github/(?:PULL_REQUEST_TEMPLATE|ISSUE_TEMPLATE/(?:bug_report|feature_request))\.md|docs/(?:(?:ACKNOWLEDGMENTS|AUDIT|PROJECT|TESTING|HANDOVER)\.md|images/(?:call|connected|guide|phone|optimization|overview)\.png)|native/(?:(?:actions|audio_test|audio_ui|benchmark|call_ui|contacts|device|device_setup|guide_ui|messages_ui|model|monitor|optimizer|optimizer_ui|paint|people_ui|priority_ui|radio|radio_ui|sms|sms_store|usb_audio|voice|voice_route|voice_route_ui|voice_ui|watch|window)\.hpp|(?:main|check)\.cpp|app\.rc|client\.ico|client\.manifest|setup\.wxs|(?:toolchain|build)\.ps1)|tests/(?:DesktopRegression\.cpp|AudioSimulation\.cpp|UiFixture\.cpp|VoiceRoute\.Tests\.ps1|SmsSimulation\.hpp)|tools/(?:(?:Test-PublicTree|Write-Notices|VoiceRoute|StageRelease)\.ps1|CloseVoiceUsb\.cpp))$'
    $checks=[ordered]@{
        'profile path'='(?i)[a-z]:[\\/]+(?:users|documents and settings)[\\/]+(?!public\b)|/(?:home|Users)/[A-Za-z0-9_-]+/'
        'credential'='(?i)\b(?:gh[pousr]_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{30,}|AKIA[A-Z0-9]{16}|sk-[a-z0-9_-]{30,}|AIza[a-z0-9_-]{32,})\b|-----BEGIN [A-Z0-9 ]*PRIVATE KEY-----'
        'embedded login'='(?i)(?:https?|ssh)://[^/\s@:]+:[^\s@/]+@|(?:password|access_token|client_secret|authorization)\s*[:=]\s*["''][a-z0-9_+/=-]{12,}'
        'subscriber number'='(?<![0-9A-Za-z])(?:\+?86[- ]?)?1[3-9][0-9]{9}(?![0-9A-Za-z])|(?<!\d\.)(?<![A-Za-z0-9])[0-9]{14,22}(?![0-9A-Za-z])'
        'device instance'='(?i)USB[\\]+VID_[0-9a-f]{4}&PID_[0-9a-f]{4}(?:&MI_\d\d)?[\\]+[A-Za-z0-9&]{5,}'
        'email'='(?i)\b[\w.+-]+@(?!users\.noreply\.github\.com\b)[\w-]+(?:\.[\w-]+)+\b'
    }
    $flags=[Collections.Generic.List[string]]::new()
    $seen=@{}
    function Test-Text([string]$Value,[string]$Location){
        foreach($rule in $checks.GetEnumerator()){
            if($Value -match $rule.Value){$flags.Add("$Location [$($rule.Key)]")}
        }
    }
    function Add-TreeEntry([string]$Line){
        if($Line -cnotmatch '^100(?:644|755) (?:blob )?([a-f0-9]{40,64})(?: 0)?\t(.+)$'){
            throw 'Unexpected Git mode or unresolved index entry.'
        }
        $oid=$Matches[1];$file=$Matches[2]
        if($file -cnotmatch $allowed){$flags.Add("Unexpected path in object $oid");return}
        if(!$seen.ContainsKey($oid)){$seen[$oid]=$file}
    }
    $current=@(git -c core.quotepath=false ls-files --stage)
    if($LASTEXITCODE -or !$current){throw 'No Git index to inspect.'}
    foreach($line in $current){Add-TreeEntry $line}
    $commits=@()
    if($History){
        $commits=@(git rev-list --all)
        if($LASTEXITCODE){throw 'Cannot enumerate history.'}
        foreach($id in $commits){
            $tree=git -c core.quotepath=false ls-tree -r --full-tree $id
            if($LASTEXITCODE){throw 'Cannot read historical tree.'}
            foreach($line in $tree){Add-TreeEntry $line}
        }
        $log=git log --all '--format=%an %ae %cn %ce %B'
        if($LASTEXITCODE){throw 'Cannot read Git metadata.'}
        Test-Text ($log -join [Environment]::NewLine) 'commit metadata'
        $tags=git for-each-ref '--format=%(refname) %(taggername) %(taggeremail) %(contents)' refs/tags
        if($LASTEXITCODE){throw 'Cannot read tag metadata.'}
        Test-Text ($tags -join [Environment]::NewLine) 'tag metadata'
    }
    $git=[Diagnostics.ProcessStartInfo]::new('git','cat-file --batch')
    $git.UseShellExecute=$false;$git.CreateNoWindow=$true
    $git.RedirectStandardOutput=$true;$git.RedirectStandardInput=$true
    $git.WorkingDirectory=$root
    $reader=[Diagnostics.Process]::Start($git)
    try{
        $raw=$reader.StandardOutput.BaseStream
        foreach($entry in $seen.GetEnumerator()){
            $reader.StandardInput.WriteLine($entry.Key);$reader.StandardInput.Flush()
            $header=''
            do{
                $byte=$raw.ReadByte()
                if($byte -lt 0 -or $header.Length -gt 100){throw 'Invalid Git object header.'}
                if($byte -ne 10){$header+=[char]$byte}
            }while($byte -ne 10)
            if($header -notmatch '^([a-f0-9]+) blob ([0-9]+)$' -or $Matches[1] -ne $entry.Key){throw 'Unexpected Git object.'}
            $length=[int]$Matches[2]
            if($length -gt 4000000){throw 'Large file requires manual review.'}
            $bytes=[byte[]]::new($length)
            $offset=0
            while($offset -lt $length){
                $size=$raw.Read($bytes,$offset,$length-$offset)
                if($size -le 0){throw 'Truncated Git object.'}
                $offset+=$size
            }
            if($raw.ReadByte() -ne 10){throw 'Bad Git object terminator.'}
            $file=$entry.Value
            if($file.EndsWith('.png')){
                if([BitConverter]::ToString($bytes,0,8) -ne '89-50-4E-47-0D-0A-1A-0A'){throw 'Unknown image format.'}
                $pos=8
                do{
                    if($pos+12 -gt $length){throw 'Truncated PNG.'}
                    $kind=[Text.Encoding]::ASCII.GetString($bytes,$pos+4,4)
                    if($kind -cnotin 'IHDR','IDAT','IEND','sRGB','gAMA','pHYs','cHRM','PLTE','tRNS'){throw "Review PNG metadata in $file"}
                    $n=[Net.IPAddress]::NetworkToHostOrder([BitConverter]::ToInt32($bytes,$pos))
                    if($n -lt 0 -or $n -gt $length){throw 'Invalid PNG length.'}
                    $pos+=12+$n
                }while($kind -cne 'IEND')
                if($pos -ne $length){throw 'Trailing bytes in screenshot.'}
            }elseif($file -eq 'native/client.ico'){
                if([BitConverter]::ToString($bytes,0,4) -ne '00-00-01-00'){throw 'Unexpected icon format.'}
            }else{
                $text=[Text.UTF8Encoding]::new($false,$true).GetString($bytes)
                if($text.Contains([char]0)){throw "Binary content in $file"}
                Test-Text $text "$file @$($entry.Key.Substring(0,8))"
            }
        }
        $reader.StandardInput.Close();$reader.WaitForExit()
        if($reader.ExitCode -ne 0){throw 'Git object inspection failed.'}
    }finally{$reader.StandardInput.Close();$reader.Dispose()}
    if($flags.Count){$flags|Sort-Object -Unique|Write-Warning;throw 'Review flagged files before publishing.'}
    [pscustomobject]@{IndexedFiles=$current.Count;Commits=$commits.Count;UniqueBlobs=$seen.Count;Flags=$flags.Count}
}finally{Pop-Location}
