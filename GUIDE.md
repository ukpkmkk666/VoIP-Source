# 代码答辩索引

使用 VS Code 打开 VoIP-Source。按 Ctrl+Shift+F 搜索下列函数名，从按钮沿调用顺序讲解。第三方协议栈入口可在解压后的 work/core/pjsip 查找。

| 问题 | 本组代码与搜索位置 | 验证方法 |
| --- | --- | --- |
| 两种模式怎样切换 | web/app.js 的 switchMode、login、dial；src/bridge.hpp 的 handleMessage；src/calls.hpp 的 command | 直拨走本地账户。代理拨号把分机号拼成 SIP URI，使用独立注册账户。注销后仍能直拨。 |
| 如何初始化 | src/main.cpp 的 wWinMain → src/phone.hpp 的 startPhone | 检查 UDP transport、回调、视频设备工厂和直拨账户。pjsua_acc_add 创建账户不一定会注册。 |
| 注册、认证和续期 | src/registration.hpp 的 login、registrationChanged、logout | 配置 reg_uri、cred_info、300 秒有效期。PJSIP 处理 Digest 和自动续期。只有 200 且有效期大于零才可按号拨打。注销删除账户并发出有效期为零的注册。 |
| 代理如何找到对方 | server/start.sh 生成本地配置 → compose.yaml 运行容器 → kamailio.cfg 的 pv_auth_check、save、lookup、record_route、t_relay | 401 是注册认证，407 是代理认证。核对转发前后同一 Call-ID 和 CSeq。Windows gateway.js 只转 UDP，认证和定位在 Kamailio。 |
| 谁发送 INVITE | web/app.js 的 dial → src/calls.hpp 的 pjsua_call_make_call | 程序设置一路语音和一路视频，协议栈生成 SIP 与 SDP。成功提交呼叫请求不代表已经接听。 |
| 180、486 从哪里来 | src/calls.hpp 的 incoming、command、state | 空闲振铃 180；拒接或忙线 486；接听 200。PJSIP 回调推动界面更新。 |
| 取消与挂断为什么共用函数 | src/calls.hpp 的 pjsua_call_hangup | 振铃后取消发 CANCEL，检查 200 的 CSeq 为 CANCEL，原 INVITE 收到 487。已接通则 BYE。 |
| 为什么静音仍可听见 | src/media.hpp 的 media 和 src/calls.hpp 的 mute 分支 | 0 号本机设备与通话槽位双向连接，静音只断开本地上行。 |
| 视频如何采集和编码 | src/camera.hpp 的 firstCamera、startCamera、readFrames → src/media.hpp 的 read_camera | DirectShow 枚举相机，FFmpeg 管道读满一帧后持锁发布。OpenH264 编码。src/webcam.js 从上游 Null 设备生成被动驱动，不要直接改 work/webcam.c。 |
| 视频如何显示 | src/media.hpp 的 receive → src/bridge.hpp 的 processEvents → web/signals.js 的 paint | PJMEDIA 解码接入会议桥；共享缓冲前半是本地、后半是远端，网页按帧复制到 Canvas。 |
| 信令时序图怎么生成 | src/signals.hpp 的 logger → web/signals.js 的 parseSignal、appendSignal、signalViews | 按 Call-ID 分组，用 CSeq 方法区分响应。TX 和 RX 仅代表本端实际观察的报文，不能推测另一跳。 |
| SDP 如何区分候选与实际编码 | web/signals.js 的 parseSignal；src/signals.hpp 的 stats | INVITE 中的 rtpmap 可能很多。比较 200 中的媒体端口与负载号，再用 pjsua_call_get_stream_info 的发送编码和实际 RTP 交叉验证。 |
| 测试证据在哪里 | tools/capture.ps1、src/test.cpp、verify.js、tests/register.js、tools/proxy-test.ps1 | 说明模拟测试服务、真实容器代理、物理双机是三种不同证据，不能混为一谈。 |

当前局限包括仅支持一个活动呼叫、默认首个摄像头、两个实验分机、局域网 UDP。时序按客户端接收事件的顺序绘制，精确时间请查 Wireshark。
## 为什么增加相机兼容模式

组长的 FFmpeg 二进制与发放版本哈希一致，合成视频正常。DirectShow 三项测试都在输出第一帧之前退出。Windows 多次记录 ucrtbase.dll 的 0xC0000005。这是发生异常的位置，不能单凭它判定运行库或驱动损坏。

- Start-Hxp-MF.cmd → src/main.cpp 解析 --mf → src/camera.hpp 的 startCamera、launchVideo。用户点击开启后才启动采集。
- src/mf_camera.cpp 的 camera 枚举第一个视频设备，stream 用 IMFSourceReader 获取 RGB32，sendSample 处理行距，sendFrame 经匿名管道送出带尺寸信息的图像。兼容模式不调用 FFmpeg 的 dshow 输入。
- src/camera.hpp 的 readFrames 仍从 FFmpeg 获取完整的 320×240 RGBA 帧，pumpCamera 更新预览。后续通话与原版相同。stopCamera 结束采集与转换进程并回收读取线程。
- tests/ui.ps1 让 Hxp 通过 Media Foundation 内存样本生成色块，Zjy 使用 FFmpeg 合成图案。测试不枚举真实摄像头。实机还要看预览、二次开关与对端画面。

## 通信记录与抓包一致性检查

- 入口为 web/index.html 的 auditLaunch 和 auditDialog。web/app.js 在 appendSignal 后把同一条记录交给 web/audit-ui.js 的 remember。用独立副本保留最近 2000 条，前端右栏仍只显示 180 条。清空将同时重置导出历史。
- src/signals.hpp 的 stats 在原有计数与发送编码之后追加当前通话 Call-ID。tick 按通话存储最后一次采样。JSON 的 counts 依次为音频发送、接收，视频发送、接收，可能比实际结束少一段，不直接作为报文相等的判据。
- web/audit.js 的 event 导出脱敏原文和前端 SDP。packets 独立读 pcapng 块、接口、IPv4 和 UDP。decodeSDP 重新解读抓包的媒体段。compare 对本机 IP 和端口过滤后在同一 Call-ID 内按方向、CSeq、请求方法或响应标签逐次匹配，检查顺序、原文和媒体映射。重传保留独立行。成功协商时按一次会话的端点和 PT 核对本机发送流。
- html 只生成转义后的静态表格。src/bridge.hpp → src/records.hpp 的 recordAction 只接受固定保存类型，在程序目录下创建通信记录，不接受网页传入的写入路径。原始抓包不上传，不写入报告。
- node tests/audit.js 使用开发目录的原始代理日志和对应抓包做回归。tests/audit-ui.ps1 依赖本机 Wireshark 及 Npcap，在测试副本生成模拟通话，真实导出两端记录，再由 WebView2 导入生成报告。测试数据不随源码发布。
