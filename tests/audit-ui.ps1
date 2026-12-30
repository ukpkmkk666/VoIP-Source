# 测试副本与正式程序隔离。只用 --smoke 模拟设备，捕获指定实验回环端口。
param([switch]$Replay)
$ErrorActionPreference='Stop'
Set-Location (Split-Path $PSScriptRoot)
$base="work/audit-e2e"
$cap="$base/loop.pcapng"
$dir="$base/a/app/通信记录"
if(!$Replay){
 foreach($r in 'a','b'){
  $app="$base/$r/app"
  New-Item -ItemType Directory -Force "$app/web","$base/$r/work"|Out-Null
  Copy-Item dist/VoIP.exe,dist/*.dll $app
  Copy-Item dist/web/* "$app/web"
  $js=(Get-Content web/app.js -Raw).Replace('send("loaded");','/* wait */')
  $js=$js.Replace('if (kind === "test") {','if (kind === "test") {if(body.includes("Zjy")) setTimeout(()=>this.dial(),2200);')
  $js=$js.Replace('this.state = x;', 'this.state=x; if(x==="incoming")setTimeout(()=>send("answer"),450);if(x==="live"&&this.uri.includes("Hxp"))setTimeout(()=>send("end"),3500);')
  $js=$js.Replace('if (kind === "reg") {','if(kind==="end")setTimeout(()=>{document.getElementById("auditLaunch").click(); document.getElementById("auditExport").click();setTimeout(()=>send("loaded"),900)},1200);if (kind === "reg") {')
  Set-Content "$app/web/app.js" $js -Encoding utf8
 }
 $start=Get-Date
 $dump='D:/VoIP-Lab/Tools/Wireshark/dumpcap.exe'
 $f='udp and host 127.0.0.1 and (port 25172 or port 25174 or portrange 24200-24227)'
 $p=Start-Process $dump -ArgumentList "-i \Device\NPF_Loopback -f ""$f"" -a duration:24 -w $cap" -WindowStyle Hidden -PassThru -RedirectStandardError "$base/cap.txt"
 Start-Sleep -Seconds 1
 if($p.HasExited){throw (Get-Content "$base/cap.txt" -Raw)}
 $b=Start-Process (Resolve-Path "$base/b/app/VoIP.exe") -ArgumentList '--smoke','--zjy','--fixture' -WindowStyle Hidden -PassThru
 Start-Sleep -Seconds 1
 $a=Start-Process (Resolve-Path "$base/a/app/VoIP.exe") -ArgumentList '--smoke','--fixture' -WindowStyle Hidden -PassThru
 foreach($x in $a,$b,$p){if(!$x.WaitForExit(42000) -or $x.ExitCode){throw '进程未正常退出'}}
 foreach($r in 'a','b'){
  $file=Get-ChildItem "$base/$r/app/通信记录/*.json" |Where-Object LastWriteTime -gt $start|Select-Object -First 1
  if(!$file){throw "未导出 $r"}
  $file.Name
 }
}
$json=Get-ChildItem "$dir/*.json" | Sort-Object LastWriteTime -Descending|Select-Object -First 1
# 新窗口导入 JSON，模拟文件选择，使用实际 Worker 和文件保存代码。
Copy-Item dist/web/* "$base/a/app/web"
$js=(Get-Content web/app.js -Raw).Replace('send("loaded");','/* wait */')
Set-Content "$base/a/app/web/app.js" $js -Encoding utf8
$auto='
setTimeout(async()=>{
 const get=id=>document.getElementById("audit"+id);
 get("Launch").click();get("Source").value="file";get("Source").onchange();
 for(const [id,name,b] of [["Import","test.json","JSON64"],["Capture","loop.pcapng","PCAP64"]]){
   const dt=new DataTransfer();dt.items.add(new File([Uint8Array.from(atob(b),s=>s.charCodeAt(0))],name));get(id).files=dt.files;
 }
 await get("Run").onclick();
 setTimeout(()=>send("loaded"),800);
},1000)'
$auto=$auto.Replace('JSON64',[Convert]::ToBase64String([IO.File]::ReadAllBytes($json.FullName))).Replace('PCAP64',[Convert]::ToBase64String([IO.File]::ReadAllBytes((Resolve-Path $cap).Path)))
Add-Content "$base/a/app/web/audit-ui.js" $auto -Encoding utf8
$start=Get-Date
$p=Start-Process (Resolve-Path "$base/a/app/VoIP.exe") -ArgumentList '--smoke','--fixture' -WindowStyle Hidden -PassThru
if(!$p.WaitForExit(42000) -or $p.ExitCode){throw '核验窗口异常'}
$report=Get-ChildItem "$dir/*.html" | Where-Object LastWriteTime -gt $start|Select-Object -First 1
if(!$report){throw '没有生成报告'}
$report.Name
if(!((Get-Content $report.FullName -Raw).Contains('所选记录一致'))){throw '核验存在差异'}
'PASS WebView2 export → import → pcapng → report'
