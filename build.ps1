param([switch]$TestOnly)
$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
$msysRoot=if(Test-Path C:/msys64/ucrt64/bin/g++.exe){"C:/msys64"}else{"D:/msys64"}
$env:Path="$msysRoot\ucrt64\bin;"+$env:Path
New-Item -ItemType Directory dist,dist/web -Force|Out-Null
Copy-Item work/ucrt64/bin/libopenh264*.dll,work/build/native/x64/WebView2Loader.dll,$msysRoot/ucrt64/bin/libgcc_s_seh-1.dll,$msysRoot/ucrt64/bin/libwinpthread-1.dll,$msysRoot/ucrt64/bin/libstdc++-6.dll dist
Copy-Item work/package/dist/vue.global.prod.js,work/package/LICENSE,web/* dist/web
Copy-Item work/bin/ffmpeg.exe dist
Copy-Item *.cmd dist
if(!$TestOnly){
    g++ -std=c++17 -O2 -Wall src/mf_camera.cpp -o dist/CameraMF.exe -lmfreadwrite -lmfplat -lmf -lmfuuid -lole32 -luuid -s
    if($LASTEXITCODE){throw 'Media Foundation capture'}
}
node src/webcam.js
$inc=@('-DPJ_AUTOCONF=1','-DPJ_IS_BIG_ENDIAN=0','-DPJ_IS_LITTLE_ENDIAN=1','-Iwork/build/native/include','-Iwork/core/third_party/yuv/include','-Iwork/ucrt64/include','-O2','-DNDEBUG')
foreach($d in 'pjlib','pjlib-util','pjmedia','pjnath','pjsip'){$inc+="-Iwork/core/$d/include"}
$libs=Get-ChildItem work/core/*/lib/*.a|Resolve-Path -Relative
gcc @inc -c work/webcam.c -o work/webcam.o
if($LASTEXITCODE){throw 'device'}
$args2=if($TestOnly){'src/test.cpp','-o','dist/Test.exe'}else{'src/main.cpp','-mwindows','-municode','-o','dist/VoIP.exe','dist/WebView2Loader.dll'}
g++ -std=c++17 @inc @args2 work/webcam.o '-Wl,--start-group' @libs '-Wl,--end-group' -Lwork/ucrt64/lib -lopenh264 -lwinmm -lws2_32 -lwsock32 -lole32 -loleaut32 -luuid -liphlpapi -lshlwapi -lquartz -lstrmiids -lwinpthread -lbcrypt -s
if($LASTEXITCODE){throw 'app'}
