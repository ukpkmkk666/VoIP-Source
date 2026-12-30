# 测试副本才启用自动拨号、接听和 FFmpeg 合成源，绝不修改分发界面。
$ErrorActionPreference='Stop'
Set-Location (Split-Path $PSScriptRoot)
foreach($r in 'a','b'){
 $dir="work/$r/app"
 New-Item -Type Directory "$dir/web","work/$r/work" -Force|Out-Null
 Copy-Item dist/VoIP.exe,dist/CameraMF.exe,dist/*.dll,dist/ffmpeg.exe $dir
 Copy-Item dist/web/* "$dir/web"
 $js=(Get-Content -Raw web/app.js).Replace('send("loaded");','send("camera");')
 $js=$js.Replace('if (kind === "test") {','if (kind === "test") {if(body.includes("Zjy"))setTimeout(()=>this.dial(),1800);else this.tab="SDP";')
 $js=$js.Replace('this.state = x;','if(x==="idle" && window.first && this.uri.includes("Hxp"))setTimeout(()=>this.dial(),700);if(x==="incoming")setTimeout(()=>send("answer"),450);this.state=x;')
 $js=$js.Replace('this.picture = true;', 'if(!this.picture){if(!window.first){window.first=true;if(this.uri.includes("Hxp"))setTimeout(()=>send("end"),1700)}else setTimeout(()=>send("loaded"),1600)}this.picture=true;')
 # 两端都必须收到实际预览，防止 PJMEDIA 的默认回环色条掩盖取帧失败。
 $js=$js.Replace('else setTimeout(()=>send("loaded"),1600)', 'else setTimeout(()=>{if(this.cam && this.state==="live")send("loaded")},1600)')
 Set-Content "$dir/web/app.js" $js
}
$start=Get-Date
$b=Start-Process (Resolve-Path work/b/app/VoIP.exe) -ArgumentList '--smoke','--zjy','--fixture' -WindowStyle Hidden -PassThru
Start-Sleep -Seconds 1
$a=Start-Process (Resolve-Path work/a/app/VoIP.exe) -ArgumentList '--smoke','--fixture','--mf' -WindowStyle Hidden -PassThru
foreach($p in $a,$b){if(!$p.WaitForExit(42000) -or $p.ExitCode){throw 'WebView2 启动失败'}}
foreach($r in 'a','b'){
 $file=Get-Item "work/$r/work/screen.png"
 if($file.LastWriteTime -lt $start -or !$file.Length){throw "缺少解码帧或界面截图 $r"}
 $file.Length
}

