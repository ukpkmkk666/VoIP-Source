# 基于SIP的VoIP音视频通信系统

[下载Windows x64运行包](https://github.com/ukpkmkk666/VoIP-Source/releases/download/v1.0.0/Windows-x64.zip) · [下载含依赖的完整源码包](https://github.com/ukpkmkk666/VoIP-Source/releases/download/v1.0.0/VoIP-Source.zip) · [版本说明及校验值](https://github.com/ukpkmkk666/VoIP-Source/releases/tag/v1.0.0)

- **直接运行**　完整解压Windows-x64.zip，进入03-Windows-x64目录。单机验证双击Loopback.cmd。双机实验可分别运行Start-Hxp-MF.cmd与Start-Zjy.cmd。详见压缩包内的运行说明。
- **编译**　推荐解压Release中的VoIP-Source.zip，进入02-VoIP-Source目录。仓库和GitHub自动生成的Source code归档不含二进制依赖。若从仓库构建，先将运行包中的ffmpeg.exe复制到仓库的work/bin/ffmpeg.exe，其余五个依赖归档由prepare.ps1下载并校验。也可直接复制完整源码包中的work目录。
- **分机模式**　见[服务器部署说明](server/README.md)。仅用于可信实验网络。单机测试和双机IP直拨无需部署代理。

---

# 计算机网络实践大作业

Windows x64 客户端，PJPROJECT 2.18 + C++17 + Vue 3.5.13 + WebView2。完整解压，保留 web、DLL 和 ffmpeg.exe。需要近期的 Microsoft Edge WebView2 Runtime。程序目录必须可写。关闭旧客户端后再试，避免端口被占用。

## 笔记本相机兼容模式

若原版打开相机后指示灯短暂亮起，接着出现无法采集或 FFmpeg 0xC0000005，先关闭原客户端和其他相机程序。组长 Hxp 使用 Start-Hxp-MF.cmd，组员 Zjy 仍可用 Start-Zjy.cmd。双方可分别选择模式。组员也有兼容入口 Start-Zjy-MF.cmd。

1. 将本版 ZIP 完整解压到一个新文件夹。若使用增量补丁，则复制补丁内全部文件到原客户端副本，与原 ffmpeg.exe 同级，替换 VoIP.exe。不要直接运行 CameraMF.exe。
2. 确认窗口标题带「相机兼容模式」。启动不会自动开摄像头。先不拨号，点「开启摄像头」，等待最多 16 秒，挥手验证本机预览。关闭摄像头再打开，确认能重复取帧。
3. 若预览正常，再拨号让对方确认能看到实时动作。Hxp 注册 3001，拨打 Zjy 的 3002。直拨仍使用对方完整 SIP 地址。无需更改服务器。
4. 若失败，记录提示中的 Media Foundation / FFmpeg、十六进制代码或超时提示。相机权限、物理遮挡和其他程序占用仍可能影响两种模式。兼容模式使用 Windows Media Foundation 首个视频输入设备，要求系统含 Media Foundation 组件。

默认脚本保留 DirectShow。兼容脚本通过 --mf 选择 CameraMF.exe 获取 RGB32 视频样本，通过内存管道送给 FFmpeg，不写入图像文件。两种入口共用缩放、帧率调整、RGBA 转换、PJSIP 与 OpenH264。测试模式使用模拟输入，不能证明物理摄像头兼容。

## 先试本机直拨

双击 Loopback.cmd，打开两个窗口，默认地址已经填好。Hxp 点发起视频通话，Zjy 接听。单机回环使用空音频和动态色条。点 FFmpeg 测试源，可传输由本机 FFmpeg 生成的彩色测试画面，不访问摄像头。右侧选时序图、SDP、报文；点击消息查看原文。重复测试接通后挂断、振铃时取消、来电时拒接。

## 通过服务器拨分机

1. 服务器电脑单独解压 VoIP-Server.zip。本机已配好 VoIP-Lab 发行版。首次在其他电脑搭建见服务器 README。仅运行客户端的一方不需要 Docker。
2. 本机练习时双击服务器目录 Start-Local.cmd，保持窗口打开，等到输出 SIP UDP 和 Ctrl+C。双击 Accounts.cmd 在本机查看两组随机口令，勿截入报告。
3. 客户端双击 Loopback.cmd，两个窗口都切换到服务器，点账户设置。服务器用 127.0.0.1、端口 5060，分别使用 3001 和 3002，认证用户名留空，输入对应密码。两个窗口均注册成功后拨分机号。右上角仍显示本机直拨地址。结束通话后可注销或切回直拨。服务器 Ctrl+C 退出，必要时运行 Stop.cmd。
4. 双机改用服务器 Start-LAN.cmd。输入服务器电脑的局域网 IPv4 和同组电脑的 IPv4，两个客户端都填服务器电脑的局域网地址。只在受信任的实验网使用，未启用 TLS、SRTP 或公网穿越。

## 双机真实通话

两台互通的 Windows 电脑分别运行 Start-Hxp.cmd 和 Start-Zjy.cmd。默认用 UDP 5080，两台都点开启摄像头并检查本地预览，麦克风接通后默认开启，建议戴耳机。直拨时将被叫右上角地址完整复制给主叫；代理模式按上节注册。轮流说话和挥手，检查双向效果。结束通话后可单独关相机。若选错网卡，关闭窗口，在命令提示符运行 Start-Hxp.cmd --bind-ip 192.168.1.23，改为本机实际 IPv4。另一端同理。检查防火墙对可信实验网络的应用放行和相机权限。

## 视频实现

FFmpeg 9.1 子进程从 DirectShow 取首个视频设备，经缩放、填边和 RGBA 转换输出 320×240、目标 15 fps 的帧。libyuv 负责会议桥的 I420 转换；OpenH264 2.7.0 编解码；PJMEDIA 传输媒体；WebView2 只读共享缓冲区绘制画面。PJMEDIA 内部的 FFmpeg 与 DSHOW 插件关闭，实际采集入口在 src/camera.hpp。参考 https://www.gyan.dev/ffmpeg/builds/ 和 https://ffmpeg.org/releases/ ，构建信息见 ffmpeg.exe -version。第三方许可见 licenses，PJPROJECT 源码见 work/pj.zip，分发时保留相应许可和源代码。

## 开发及测试

源码包解压到无空格的短路径。准备 PowerShell 7、Node.js 22+、Windows tar，及 D:\msys64 中的 MSYS2 UCRT64 GCC/G++、bash、tar、zstd。其他路径需调整 prepare.ps1、build.ps1、package.ps1。运行 ./prepare.ps1 从头构建；日常修改后运行 ./build.ps1 与 ./build.ps1 -TestOnly。node verify.js 验证三种直拨流程，node tests/sdp.js 检查协商结果，./tests/ui.ps1 在独立测试副本验证双窗口，./package.ps1 生成三个 ZIP。

在源码根目录打开 PowerShell 7。先退出占用回环端口的客户端。安装 Wireshark 和 Npcap 后执行以下命令，自动捕获并分析。register 和 wrong 用的是独立测试服务，并非 Kamailio。
```powershell
foreach ($s in 'normal','cancel','reject','register','wrong') { ./tools/capture.ps1 -Scene $s }
```
真实服务器回环验证请先启动 Start-Local.cmd，然后运行 ./tools/proxy-test.ps1 -Gateway 127.0.0.1。双机抓包先用 dumpcap.exe -D 找接口编号，再把下一行参数换成本机实际数据，在窗口提示后拨号。
```powershell
./tools/capture.ps1 -Scene manual -Adapter 5 -LocalIP 192.168.1.23 -Label proxy-normal -Seconds 45
```
输出放在 captures，含 pcapng、SIP 帧表及 RTP 流统计。默认媒体端口过滤范围 4000–4099；如起始端口改变须同步调整。其他 Wireshark 路径用 -Wireshark 指定。仅采集获准的实验流量。抓包可能含身份摘要和音视频，不公开分享。
本机代理模式的自动抓包：先启动 Start-Local.cmd，关掉占用回环端口的窗口，运行 ./tools/capture.ps1 -Scene proxy。将记录错误密码、注册、三类代理通话和注销，约 40 秒。


## 导出通信记录与核验

使用完整客户端，点击顶栏「导出通信记录」。挂断后先导出 JSON，再选择同一次实验的 pcapng，点击「比对并保存报告」。输入记录可以是当前窗口的所选范围或曾经保存的 JSON。点「打开记录目录」查看 HTML 与 JSON。操作及样例见随包的《通信记录核验操作手册.html》。记录不包含媒体文件。IP 和账号等信息只在组内使用。关闭或清空之前先导出。
