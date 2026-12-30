$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
$msysRoot=if(Test-Path C:/msys64/ucrt64/bin/g++.exe){"C:/msys64"}else{"D:/msys64"}
$release='Windows-x64'
New-Item -ItemType Directory $release,"$release/web","$release/licenses" -Force|Out-Null
Copy-Item dist/VoIP.exe,dist/CameraMF.exe,dist/ffmpeg.exe,dist/*.dll,*.cmd,README.md $release
Copy-Item tools/通信记录核验操作手册.html $release
Copy-Item dist/web/* "$release/web"
Copy-Item work/core/COPYING "$release/licenses/PJPROJECT.txt"
Copy-Item work/LICENSE "$release/licenses/FFmpeg.txt"
Copy-Item work/LICENSE.txt "$release/licenses/WebView2.txt"
Copy-Item work/ucrt64/share/licenses/openh264/LICENSE "$release/licenses/OpenH264.txt"
Copy-Item work/core/third_party/yuv/LICENSE* "$release/licenses"
Copy-Item $msysRoot/ucrt64/share/licenses/libgcc/* "$release/licenses"
Copy-Item $msysRoot/ucrt64/share/licenses/libwinpthread/COPYING "$release/licenses/winpthread.txt"
tar.exe -a --options zip:hdrcharset=UTF-8 -cf VoIP-Windows-x64.zip -C $release VoIP.exe CameraMF.exe ffmpeg.exe Start-Hxp.cmd Start-Zjy.cmd Start-Hxp-MF.cmd Start-Zjy-MF.cmd Loopback.cmd README.md 通信记录核验操作手册.html web licenses WebView2Loader.dll libopenh264-8.dll libgcc_s_seh-1.dll libstdc++-6.dll libwinpthread-1.dll
if($LASTEXITCODE){throw 'release archive'}
tar.exe -a --options zip:hdrcharset=UTF-8 -cf VoIP-Source.zip src web .clang-format server tools tests README.md GUIDE.md work/bin/ffmpeg.exe work/LICENSE prepare.ps1 build.ps1 compile-core.sh verify.js package.ps1 Start-Hxp.cmd Start-Zjy.cmd Start-Hxp-MF.cmd Start-Zjy-MF.cmd Loopback.cmd work/pj.zip work/web.zip work/h.zst work/make.zst work/vue.tgz
if($LASTEXITCODE){throw 'source archive'}
tar.exe -a --options zip:hdrcharset=UTF-8 -cf VoIP-Server.zip -C server .
if($LASTEXITCODE){throw 'server archive'}


# 保留旧客户端的 FFmpeg 与 DLL，小补丁同步更新可执行文件及网页。
tar.exe -a --options zip:hdrcharset=UTF-8 -cf Hxp-Camera-Fix.zip -C Windows-x64 VoIP.exe CameraMF.exe Start-Hxp-MF.cmd Start-Zjy-MF.cmd README.md 通信记录核验操作手册.html web
if($LASTEXITCODE){throw 'patch'}
