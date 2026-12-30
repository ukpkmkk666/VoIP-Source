# PowerShell 7. Extract pinned, project-local dependencies without system installs.
$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
$msysRoot=if(Test-Path C:/msys64/ucrt64/bin/g++.exe){"C:/msys64"}else{"D:/msys64"}
New-Item -ItemType Directory work,work/core -Force|Out-Null
function Get-ArchiveFile($file,$hash,$url){
    $path=Join-Path work $file
    if(!(Test-Path $path)){curl.exe -fLsS --retry 3 $url -o $path}
    if((Get-FileHash $path).Hash -ne $hash){throw "Checksum mismatch: $file"}
}
Get-ArchiveFile pj.zip 6767DF1355CFD9EAC80E50BA1187C2F27FCD30DD61D0E76098A219576B3FC8C5 https://codeload.github.com/pjsip/pjproject/zip/refs/tags/2.18
Get-ArchiveFile web.zip EF128016DD1E51C59178C827ED5B8AA3322C57AFA8675D930F8109505542AD74 https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/1.0.2903.40/microsoft.web.webview2.1.0.2903.40.nupkg
Get-ArchiveFile vue.tgz D28CF28245139A84AB37FA3AEE023BE0857D235AD5887AF5D856CCBE57A0E1DF https://registry.npmjs.org/vue/-/vue-3.5.13.tgz
Get-ArchiveFile h.zst E73F2C6DC5AFDB69D98DA8CA89D494F606E5F5B01768071132DAB8F02950CFAE https://repo.msys2.org/mingw/ucrt64/mingw-w64-ucrt-x86_64-openh264-2.7.0-1-any.pkg.tar.zst
Get-ArchiveFile make.zst AF0BDBA17F06FE037F0194069ADAA31A8FE45F1A11381501896AEA1FAE37BD5D https://repo.msys2.org/msys/x86_64/make-4.4.1-3-x86_64.pkg.tar.zst
if((Get-FileHash work/bin/ffmpeg.exe).Hash -ne 'ED8F66CB877087A96F5BBB40A2944F0E764F2AD8870D5CB647360D912E62BC07'){throw 'FFmpeg x64 checksum mismatch'}
tar.exe -xf work/pj.zip -C work/core --strip-components 1
if($LASTEXITCODE){throw 'pjproject'}
tar.exe -xf work/web.zip -C work build/native/include/WebView2.h build/native/x64/WebView2Loader.dll LICENSE.txt
if($LASTEXITCODE){throw 'webview'}
tar.exe -xf work/vue.tgz -C work package/dist/vue.global.prod.js package/LICENSE
if($LASTEXITCODE){throw 'vue'}
Copy-Item src/config_site.h work/core/pjlib/include/pj/config_site.h
$env:MSYSTEM='UCRT64'
$env:LANG='C.UTF-8'
& "$msysRoot/usr/bin/bash.exe" compile-core.sh
if($LASTEXITCODE){throw 'Check work/cfg.log and work/lib.log'}
./build.ps1
./build.ps1 -TestOnly