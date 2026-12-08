# .232 发送背压修复验收

目标为 192.168.110.232 上 H.264 RTP 到 HEVC 1920×1080、30 fps、CBR 6000 kbps 的 MPEG-TS/RTP。接收机为 192.168.110.204 的 WLAN。原片 SHA-256 为 `6e0de760672a6b8386b59b22f824de442e2a5ef7594d7b872c6851b64cabca9b`，仅视频，A/V 漂移不适用。原 SDK、已部署 CLI 和便携库保留。候选在独立目录 `/tmp/mt232-sender-f53b64c2`，沿用旧包 lib，与原包同样的 RUNPATH。首轮 .229 链接遇到原环境的 MPP user data 符号缺失，按既有 RK843 依赖环境增量链接成功。

## c28508a1 构图失败

普通 Qt VLC PID 45172，窗口标题 `rtp://:42870 - VLC media player`。dumpcap PID 47560 只采 WLAN 的该 UDP 端口，pcapng 516 字节。候选 SHA-256 为 `5473cfd5fc1139f112932c7ddacbf4a900009c9b4fb91bc3966e31446b471309`。监控脚本 PID 1626540，CLI 1626543，源 1626557；RKMPP 选出 HEVC 编码链，在构图阶段退出 1，原始错误为 `InvalidArgument: Linux UDP charge probe requires a destination and planned datagram geometry`。唯一采样为 CPU 0%、RSS 14148 KiB。源在判定失败后收 SIGINT 退出 255。

仅在候选进程上执行 `gdb -q -batch -x "$folder/inspect.gdb" --args "$folder/bin/media_transcode_realtime_video_cli"`，其余参数相同。监控脚本 PID 1628026，GDB 1628029，被调试 CLI 1628040，源 1628074。GDB 在 `MediaDatagramSocketBufferPlatformCapabilityProbe::scan` 入口记录 AArch64 实参和调用栈后继续。模板激活时目的地为 192.168.110.204:42870；从 DAG 选项解码后进入 `MediaTsFinalGraphStoragePlanner::plan` 时地址为空、端口为 0。两次 UDP 负载均为 1328 字节、包数 62、MTU 1500、路由负载上限 1472。CLI 退出 1，GDB 退出 0，源 SIGINT 退出 255。e6cb39f0 已修复选项读写并增加部署信封的目的地校验。这两轮无播放验收结果。

```powershell
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --no-qt-minimal-view --embedded-video --no-fullscreen --network-caching=1000 --video-filter=scene --scene-ratio=600 --scene-format=png --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=mt232-c28508a1- rtp://@:42870
D:/Wireshark/dumpcap.exe -i 5 -f "src host 192.168.110.232 and udp dst port 42870" -a duration:180 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt232-c28508a1.pcapng -q
```

板端运行脚本由 `bash run.sh /tmp/mt232-sender-f53b64c2 c28508a1` 启动。以下为实际脚本。诊断轮使用相同脚本，将 CLI 的 `stdbuf -oL -eL` 替换为上述 GDB 前缀，运行目录名为 geometry。

```bash
set -u
cd "$1"
folder="$PWD"
run="$2"
mkdir "$run" || exit 1
cd "$run"
mkfifo control
exec 3<>control
stdbuf -oL -eL "$folder/bin/media_transcode_realtime_video_cli" --media-id mt232-sender --input-type rtp --video-rtp-url rtp://192.168.110.232:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.110.204 --rtp-port 42870 --sdp single.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 30 --bitrate 6000 --gop 60 --no-audio <control >cli.log 2>&1 &
cli=$!
echo "$cli" >cli.pid
sleep 1
/usr/bin/ffmpeg -nostdin -hide_banner -loglevel error -re -i "$folder/source.mp4" -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.110.232:61030?pkt_size=1200' >source.sdp 2>source.log &
src=$!
echo "$src" >source.pid
while kill -0 "$cli" 2>/dev/null; do
 date +%s.%N >>metrics.log
 ps -p "$cli" -o pid=,%cpu=,rss=,nlwp= >>metrics.log
 echo 'status 1' >&3
 sleep 2
done
wait "$cli"; echo "$?" >cli.status
if kill -0 "$src" 2>/dev/null; then kill -INT "$src"; echo interrupted >source.stop; fi
wait "$src"; echo "$?" >source.status
exec 3>&-
```


## e6cb39f0 原参数首轮

候选哈希 `18c5b6b37b83bc55134b4bd7e06d6d2c9c6be6252b530ba67deef4abd4b032cb`，Qt VLC 8656，dumpcap 44348，抓包持续时间 170 秒，文件和截图前缀改为 mt232-e6cb39f0。监控 1631609，CLI 1631612，源 1631617。原命令在输入探测时报 `AllocationFailed: raw RTP probe exceeded total byte capacity: observed_bytes=4999040 capacity=5000000`，CLI 退出 1，清理源退出 255；采样 CPU 15.8%、RSS 24124 KiB。未进入输出图。接收窗口和抓包继续服务同一候选的重试。

## e6cb39f0 同规格自然背压

运行目录 e6cb39f0-r2，监控/CLI/源 PID 1632475/1632478/1632514。原参数回放 120 秒，源自然退出 0。CLI 报告 output_id=1 running 共 62 次。11:25:30/11:26:40/11:27:02 的编码推入数分别为 2892/10844/13164，最后推入/弹出均为 13400。sender generation=1，实际提交 55064，WouldBlock 840、可写等待 839，超期未交 15960、超期后已交 1。最后已提交全局序号 71024。socket 单端点请求 71424、读回 142848，聚合 285696，排程队列最大 41 包/55596 线路字节。CPU 为八核整机平均 2.77%、峰值 4.62%；工作集由 28520448 B 到 33046528 B。停源后 CLI 以 `NotInitialized: realtime runtime made no progress before timeout` 退出 1。sender 结束时共享服务未标为失败，时间戳交付证据未覆盖。

接收捕获 105.689 秒、48727 个 PT33 包，唯一 SSRC 0x333489c3，29 次相邻序号缺口，抓包有时长上限。接收 TS 的 ffprobe 为 HEVC 1920×1080 30 fps，离线非严格解码在 55–100 s 每 5 秒得到不同帧指纹；严格解码 `ffmpeg -xerror -i mt232-e6cb39f0.ts -map 0:v:0 -f null NUL` 遇损坏 TS 包退出 -1094995529。Qt 首四次快照均为不同图像；01801 为本机 11:26:53，02401/03001 为 11:27:38/11:28:24，像素与 01801 一致，后两次采样在停流后。自然链路实证经历背压后继续编码、发包；未通过严格解码或停源收尾。无逐次 EAGAIN 时间，不以总数推断某张快照的恢复时刻。

## e6cb39f0 单套接字受控诊断

CLI 1638583、源 1638602、监控 1638580、Qt VLC 480、dumpcap 45436。运行目录 controlled，FFmpeg 和 CLI 参数同前。启动 CLI 时以 `env LD_PRELOAD="$folder/sender-window.so" stdbuf -oL -eL` 替换原 stdbuf 前缀。VLC 的 scene-ratio 改为 60，前缀 mt232-controlled-；抓包 200 秒。临时库由 `gcc -Wall -Wextra -Werror -shared -fPIC sender-window.c -o sender-window.so -ldl` 生成，源码 SHA-256 728bdb4eb6142f5b0e56e068f3555972caf65f50d23ef7b8ec882077da63a035。它只在首次向 192.168.110.204:42870 发送后第 18 秒起对该线程、该 FD 的 sendmmsg 返回 EAGAIN，持续 1.2 秒；在该窗口从原两项 poll 的目标 FD 临时屏蔽 POLLOUT，并保留停止事件和原超时。窗口外转给原系统调用。网络配置不变。

FD 53 的实际窗口是板端 Unix ns 1796614283024603359–1796614284224776748，28 次注入；窗口内生产报告的编码推入为 1926、1956、1986、2016、2046，同期 output_id=1 running，解除后继续至 2228。实测 Windows 时钟比板端快 12.724 s，最短往返 54.7 ms。接收窗口最先 26 ms 仍有 14 个包抵达，末包 RTP 序号 18175，解除后约 27 ms 收到 18569；两者 SSRC 都是 0x333489c3。从解除后 +0.1 到 +15 s 的接收 TS 独立解码可得 6 个 HEVC NAL type 19 IDR；首个可解 I 帧始于 +0.853 s 的 RTP 19312，下个 PES 在 +0.887 s。Qt 快照 +1.28、+7.41、+9.45 s 均为不同画面。

源自然结束 0，累计 62 次 output_id=1 running；编码推入/弹出均 13276，八核整机 CPU 平均 2.88%、峰值 5.26%，工作集由 28545024 到 33435648 B。sender generation=1，提交 54373、WouldBlock/等待各 866、超期未交 16195、迟交 0，最后已提交全局序号 70568。源停止后 CLI 以 no progress before timeout 退出 1。

**末段 VLC 冻结。** 解除后 +55.6 s 起原生快照持续相同，涵盖 +60 到 +99.8 s 的源运行时段。末段 +55.6 至 +98 s 单独截取 19107 个 RTP 包（42.342 秒），该段解出多张独立 I 帧，离线每五秒画面指纹全部不同。同期 PID 257 有 14 次 TS 连续计数缺口，PAT 和 PMT 各 4 次。接收端 PCR 与到达时间周期性错位，例如 +65.332 s 处相邻 PCR 差 67 ms 而接收间隔 4.101 s，随后数毫秒内 PCR 跳约 4 秒。完整 124.708 s 接收 54250 个同 SSRC RTP 包，37 次序号缺口。短窗口恢复成立，整轮播放不通过。单侧包时间不能区分发送延迟与无线交付延迟。

## 双端时间与 VLC 解码日志

运行目录 clock，监控/CLI/源 PID 1643764/1643767/1643774，Qt VLC 47768，dumpcap 43728，板端采包 1643762。不注入故障。VLC 缓存仍为 1000 ms、scene-ratio=60，增加 `--file-logging --log-verbose=2 --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt232-clock-vlc.log`，前缀和抓包文件使用 mt232-clock。板端 `python3 wire.py clock-wire.log` 在 wlan0 使用 AF_PACKET/SOCK_DGRAM，socket filter 只允许 IPv4 UDP 192.168.110.232→192.168.110.204:42870。逐个 PACKET_OUTGOING 记录 SO_TIMESTAMPNS、RTP 序号、SSRC、UDP 负载长度及 CRC32。程序 SHA-256 为 613bd3f78c40180c6c3ad9f2a980e093a4624fb3d8aa3cc5e568ed07c5b356e9。

板端捕获 55669 个媒体 RTP，接收 55463 个，后者全部按序号、SSRC、长度和 CRC32 匹配到发送记录。九次超过 0.8 秒的接收间隔以约 15 秒周期出现，范围 4.089–4.140 秒；对应的同一对数据报在板端 wlan0 出站钩子间隔为 0–67 ms，九次 RTP 序号均相邻。例如 9397→9398 为接收 4.119 秒、发端 27 ms，63373→63374 为 4.119 秒、26 ms。板端 AF_PACKET 时间位于实际无线交付前。间隔发生在该钩子与 Windows 抓包之间；无法拆分驱动、空口与接收 WLAN 堆栈用时。

Qt 的原生 scene PNG 从接收起 15.29 秒的 00241 起至 128.58 秒，共 27 张相同。VLC 报 D3D11VA 图像分配失败三次、avcodec_send_packet critical error、picture is too late（超过 3.6 s）、PCR too late 五次、ES_OUT_RESET_PCR 与 buffer deadlock prevented。一轮重新缓冲在 43 ms 内收齐 4000 ms 媒体。TS 连续计数和 RTP 均有缺口。发送端累计提交 55700（媒体 55669、控制 31），WouldBlock/等待各 828，超期未交 15771，迟交 0；编码推入/弹出 13520。八核整机平均 2.90%、峰值 4.69%，工作集 28528640→33382400 B。源退出 0，停源后 CLI 超时退出 1。这轮同时记录交付抖动、时钟重置和硬解失败，无法把 VLC 冻结单独归于其中一项。

## 无 scene 的普通 Qt 对照

运行目录 native，监控/CLI/源 PID 1646855/1646858/1646896，VLC 25532，dumpcap 18980，抓包 160 s。板端 CLI、FFmpeg 参数同前。VLC 无 scene，使用标准窗口、默认硬解、1000 ms 缓存，执行三次本机原生快照请求。实际命令如下。

```powershell
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --no-qt-minimal-view --embedded-video --no-fullscreen --network-caching=1000 --extraintf=http --http-host=127.0.0.1 --http-port=63232 --http-password=mt232-local --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=mt232-native- --snapshot-format=png --file-logging --log-verbose=2 --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt232-native-vlc.log rtp://@:42870
Invoke-RestMethod -Uri 'http://127.0.0.1:63232/requests/status.json?command=snapshot' -Headers @{Authorization='Basic Om10MjMyLWxvY2Fs'}
```

接收包时间 11:39:16.631 至 11:41:21.293。11:39:44、11:40:30、11:42:09 的三张原生 PNG 哈希前缀为 f19b7f262fc27d34、9d51ebb09b0dd24b、72deba44870f6f2a，第三次已停流。原片有相似片段，64×36 缩略图与原片每秒 6 帧比较无法唯一确定截图的源时刻。VLC HTTP 三次均报 decoded=2/displayed=0，计数与实际快照不符。VLC 日志仍有 D3D11VA 图像分配失败与 avcodec_send_packet critical error 各一次、PCR too late 五次及 buffer deadlock 三次，移除 scene 后仍可见异常。手动采样条目不足以证明末段连续播放。源退出 0，CLI 停源后以同一无进展错误退出 1。编码推入/弹出均为 13764，提交数据报 57155，WouldBlock/等待 818，超期未交 15639、迟交 1。平均和峰值整机 CPU 2.79%/5.76%，峰值工作集 33120256 B。

## 单解码线程的普通 Qt 对照

运行目录 onethread，监控/CLI/源 PID 1650892/1650895/1650902，VLC 43872，dumpcap 34024。相对无 scene 对照，VLC 命令只增加 `--avcodec-threads=1`，产物前缀改为 mt232-onethread；D3D11VA 仍启用。五次原生快照内容均不同，分别位于首个 RTP 后 13.5、36.9、71.1、95.9、118.5 秒，SHA-256 前缀为 a055abb91aaf385a、87c54f43ad658270、75b86a989a35dc9a、bb9dcee00c832ddf、5e2fa53b6b037f8c。接收覆盖 124.672 s。本轮未见 D3D11VA 图像分配失败或 avcodec_send_packet critical error，仍有 PCR 过晚 4 次、buffer deadlock prevented 4 次和画面过晚 48 次。证据支持各采样时刻有新画面，未证明所有帧连续交付。源退出 0、停源后 CLI 无进展超时退出 1；编码 12924，实际提交 53526，WouldBlock/等待 807，超期未交 15042，迟交 1。CPU 整机平均 2.68%/峰值 5.24%，峰值工作集 33366016 B。此设置仅作播放器诊断，默认 Qt 验收仍未通过。

## 部署和回退

.232 独立保留 `/opt/media-transcode-realtime-candidate-e6cb39f0/bin/media_transcode_realtime_video_cli`，SHA-256 为 `18c5b6b37b83bc55134b4bd7e06d6d2c9c6be6252b530ba67deef4abd4b032cb`。该目录的 lib 符号链接引用现有 bc0a5dda 正式便携包。原包 CLI 为 `/opt/media-transcode-beta-rkmpp-bc0a5dda-20261204-portable-aarch64/bin/media_transcode_realtime_video_cli`，SHA-256 为 `5121c166be55cab6183dae99b7910858b7ed1aaa3149d45928fa12f169fbd0c2`，可直接运行回退版本。候选没有覆盖旧安装，也未设置为系统默认。

.229 保留 `/home/tang/mt232-sender-20261207/{src,build,candidate-cli,SOURCE_REVISION}`。原构建树的 CLI 仍为 `50e25f602a3a4693fa0d48bab65e7ae1bfb1ae93eb882815423d062667af6b28`。本轮真实链路以发送器继续工作为已证范围；无线交付空洞、默认 Qt 连续播放及停源自然收尾仍有未通过项。

本轮各 PID 已退出，Windows 的 UDP 42870 监听及 .232 临时工作目录均已清除；临时抓包、截图、离线解码 TS、日志、诊断工具及本轮上传的原片副本已逐项清理，用户指定的本机标准源保留。
