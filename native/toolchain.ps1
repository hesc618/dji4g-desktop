# Optional development dependencies. Not used by the installed app.
[CmdletBinding()]
param([string]$DevRoot="$env:LOCALAPPDATA\DJI4G-Dev")
$ErrorActionPreference='Stop'
New-Item -ItemType Directory -Force -Path $DevRoot | Out-Null
function Install-BuildArchive([string]$Uri,[string]$Digest,[string]$Dir,[string]$File) {
    if(Test-Path (Join-Path $Dir $File)){return}
    $archive=Join-Path $DevRoot ("download-"+[Guid]::NewGuid().ToString("N")+".zip")
    try {
        curl.exe -fsSL --retry 2 -o $archive $Uri
        if($LASTEXITCODE -ne 0 -or (Get-FileHash $archive -Algorithm SHA256).Hash -ne $Digest){throw "Download verification failed for $Uri"}
        New-Item -ItemType Directory -Force -Path $Dir | Out-Null
        tar.exe -xf $archive -C $Dir
        if($LASTEXITCODE -ne 0 -or !(Test-Path (Join-Path $Dir $File))){throw "Extraction failed for $Uri"}
    }finally{if(Test-Path $archive){Remove-Item -LiteralPath $archive}}
}
Install-BuildArchive 'https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/llvm-mingw-20261215-ucrt-x86_64.zip' '3A8A99A53BA23F48E8F9C41214E3170A97AEB1B0B7D9DD2EB4E2C514669A2797' $DevRoot 'llvm-mingw-20261215-ucrt-x86_64\bin\clang++.exe'
Install-BuildArchive 'https://github.com/wixtoolset/wix3/releases/download/wix3141rtm/wix314-binaries.zip' '6AC824E1642D6F7277D0ED7EA09411A508F6116BA6FAE0AA5F2C7DAA2FF43D31' (Join-Path $DevRoot 'wix314') 'candle.exe'
