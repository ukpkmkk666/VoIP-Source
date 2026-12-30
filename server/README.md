# SIP 代理实验

在已配置的本机双击 Start-Local.cmd，在另一窗口双击 Accounts.cmd 查看自动生成的两组测试凭据。保持服务器窗口打开。客户端启动 Loopback.cmd，两端点击「切换到服务器」「账户设置」，服务器为 127.0.0.1，端口 5060，账号分别为 3001 与 3002，认证用户名留空即可。注册成功后拨打对方账号。按 Ctrl+C 关闭服务器，必要时运行 Stop.cmd。

双机时改用 Start-LAN.cmd，按提示输入本机与组员的局域网 IPv4，两个客户端均填写服务器电脑的局域网地址。请勿填写 WSL 内部地址。网关仅接受这两台电脑的实验端口，Windows 防火墙需允许可信专用网络内有关程序通信。不要暴露到公网或使用真实密码。信令经代理，媒体在客户端之间直传。

首次在新服务器电脑上配置，需要 Windows x64、Node.js 22+ 和 WSL2。只在专用实验发行版执行以下命令，setup.sh 会停用该发行版的系统 Kamailio，以免抢占容器端口。没有 D 盘时调整 --location。
```
wsl --install -d Debian --name VoIP-Lab --location D:\VoIP-Lab\Data\Debian --no-launch --web-download
wsl -d VoIP-Lab -u root -- bash setup.sh
```
以上命令在 server 文件夹执行，使用 Debian 13。首次配置需联网。镜像使用 Debian 软件包中的 Kamailio 和运行库在本地生成。分机口令存放在发行版 /var/lib/voip-lab/accounts，不会打包。只有服务器电脑需要部署。网络改变时先停止再重新启动。仅支持本实验的两个账户和 UDP，不含公网 NAT 穿越、TURN、TLS 或 SRTP。