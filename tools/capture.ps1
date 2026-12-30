# 从项目根目录运行。默认仅采集实验回环端口，物理网卡模式需要明确指定本机地址。
param([ValidateSet('normal','cancel','reject','register','wrong','proxy','manual')][string]$Scene='normal',
[string]$Adapter='\Device\NPF_Loopback',[ipaddress]$LocalIP,[int]$Seconds=30,
[string]$Wireshark='D:\VoIP-Lab\Tools\Wireshark',[string]$Label='manual')
$ErrorActionPreference='Stop'
Set-Location (Split-Path $PSScriptRoot)
if(!(Test-Path "$Wireshark/dumpcap.exe")){$Wireshark="$env:ProgramFiles\Wireshark"}
$dump="$Wireshark/dumpcap.exe"
$tshark="$Wireshark/tshark.exe"
if(!(Test-Path $dump) -or !(Test-Path $tshark)){throw '请安装 Wireshark、TShark 和 Npcap'}
New-Item -Type Directory captures -Force|Out-Null
$filter='udp and host 127.0.0.1 and (port 5060 or port 25172 or port 25174 or portrange 24200-24227)'
if($Scene -eq 'manual'){
 if(!$LocalIP -or $Adapter -notmatch '^\d+$' -or $Label -notmatch '^[\w-]+$'){throw '请指定 -Adapter 接口编号 -LocalIP 本机IP -Label 场景名'}
 $filter="udp and host $LocalIP and (port 5060 or port 5080 or portrange 4000-4099)"
}else{$Label=$Scene;$Seconds=if($Scene -eq 'normal'){10}elseif($Scene -eq 'proxy'){40}else{7}}
$file="captures/$Label-$(Get-Date -Format yyyyMMdd-HHmmss).pcapng"
$p=Start-Process $dump -ArgumentList "-i $Adapter -f ""$filter"" -a duration:$Seconds -w $file" -PassThru -WindowStyle Hidden -RedirectStandardError "$file.capture.txt"
Start-Sleep -Milliseconds 1250
if($p.HasExited){throw (Get-Content "$file.capture.txt" -Raw)}
Write-Host "正在捕获 $file"
if($Scene -eq 'manual'){Write-Host "现在开始操作，$Seconds 秒后停止"}
elseif($Scene -eq 'proxy'){./tools/proxy-test.ps1 -Gateway 127.0.0.1}
elseif($Scene -in 'register','wrong'){node tests/register.js $Scene}
else{node verify.js $Scene}
$rc=$LASTEXITCODE
$p.WaitForExit()
if($p.ExitCode -ne 0){throw 'dumpcap failed'}
# 先解码 SIP，使 Wireshark 能根据 SDP 识别动态 RTP 端口。
$decode=@()
foreach($port in 25060,25172,25174,5080){$decode+=@('-d',"udp.port==$port,sip")}
$fields=@()
foreach($key in 'frame.number','ip.src','udp.srcport','ip.dst','udp.dstport','sip.Call-ID','sip.CSeq.seq','sip.CSeq.method','sip.Method','sip.Status-Code','sdp.media'){
 $fields+=@('-e',$key)
}
& $tshark -n -r $file @decode -Y sip -T fields -E header=y @fields |Tee-Object "$file.sip.tsv"
if($LASTEXITCODE){throw 'SIP analysis failed'}
& $tshark -n -r $file @decode -q -z rtp,streams |Tee-Object "$file.rtp.txt"
if($LASTEXITCODE -or ($Scene -ne 'manual' -and $rc)){throw '场景或媒体分析失败，请检查结果'}

