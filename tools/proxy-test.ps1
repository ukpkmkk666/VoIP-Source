param([ipaddress]$Gateway)
$ErrorActionPreference='Stop'
Set-Location (Split-Path $PSScriptRoot)
$env:WSL_UTF8='1'
# 从专用发行版读取本机实验凭据。只传给子进程，不输出和保存。
$accounts=wsl.exe -d VoIP-Lab -u root -- cat /var/lib/voip-lab/accounts
if($LASTEXITCODE){throw '先启动实验服务器'}
$env:LAB_A=$accounts[0].Split(' ')[1]
$env:LAB_B=$accounts[1].Split(' ')[1]
$env:LAB_SERVER=(wsl.exe -d VoIP-Lab -u root -- hostname -I).Trim().Split(' ')[0]
$env:LAB_BIND=(wsl.exe -d VoIP-Lab -u root -- ip route show default).Trim().Split(' ')[2]
if($Gateway){$env:LAB_SERVER=$env:LAB_BIND=$Gateway.ToString()}
try{
 ./dist/Test.exe a bad
 if($LASTEXITCODE){throw '错误密码测试失败'}
 foreach($scenario in 'normal','cancel','reject'){
 node verify.js $scenario
 if($LASTEXITCODE){throw "failed $scenario"}
 }
}finally{
 $env:LAB_A=$env:LAB_B=$env:LAB_SERVER=$env:LAB_BIND=$null
}