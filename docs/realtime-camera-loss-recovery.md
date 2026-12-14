# 摄像机双向抓包与视频恢复

2026-12-14 在 .229 的 218e65d5 portable 和 .232 的同一归档校验副本上验证。两台设备均在本机同时记录对应输入和输出，抓包时钟只在各自板内比较。
## 验证条件

原生摄像机 `34020000001320000071_34020000001320000071` H.264 1280×720 25 fps，按独立 SSRC 调用 .232 的 startSendRtp 和 stopSendRtp，原生 RTP PT 96，90 kHz，UDP，use_ps=0。每组供源 120 秒，视频单轨，无音频漂移项。到时先停本轮 SSRC，保留业务会话，观察退出，再由调用方发 SIGINT。每次运行的入口、地址、PID 和结果见下文。三出口并发时 .232 执行无线和回环两个会话，数据用于功能覆盖，不能视为单因素网卡性能对照。

| 接口 | 板端输入 | 目标 | VLC RC |
|---|---|---|---|
| eth0 | 192.168.130.229:61982 | 192.168.96.122:42992 | 63382 |
| wlan0 | 192.168.110.232:61984 | 192.168.96.122:42994 | 63384 |
| lo | 192.168.110.232:61986 | 127.0.0.1:42996 | 63386 |

### 实际命令模板

`id` 为轮次，`iface` 为上表接口，`name=r218-$id-$iface`，`d=/tmp/mt218e65d5-validation/r$id$iface`，SSRC 为 21865000 + 10 × id + 接口行号（从 0 计）。输入和输出地址端口由上表填入。CLI 和 C 示例从各自 bin 运行，portable 清除 LD_LIBRARY_PATH、LD_PRELOAD、LD_AUDIT。预验收使用 build 和明确的 FFmpeg、GCC 运行库。

```sh
media_transcode_realtime_video_cli --media-id "$name" --input-type rtp --video-rtp-url "rtp://$ip:$p" --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 60000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-codec "$codec" --width "$w" --height "$h" --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host "$host" --rtp-port "$q" --egress-capacity-bps 50000000 --sdp "$d/out.sdp"
realtime_beta_c "$name" "$ip" "$p" h264 96 90000 "$host" "$q" "$codec" "$w" "$h" 30 1 60 cbr 6000000 50000000
D:/VideoLAN/VLC/vlc.exe --intf=qt --no-one-instance --extraintf=rc --rc-quiet --rc-host=127.0.0.1:$rc --snapshot-format=png --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=$name- rtp://@$host:$q
runuser -u user -- env DISPLAY=:0 XAUTHORITY=/run/user/1002/gdm/Xauthority XDG_RUNTIME_DIR=/run/user/1002 DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1002/bus /usr/bin/vlc --intf=qt --no-one-instance --no-qt-privacy-ask --no-qt-minimal-view --extraintf=oldrc --rc-fake-tty --rc-host=127.0.0.1:63386 --snapshot-format=png --snapshot-path=$d/snap --snapshot-prefix=$name- rtp://@127.0.0.1:42996
tcpdump -ni any -s 0 -B 12288 -w wire.pcap udp dst port "$q" or udp dst port "$p"
/usr/bin/ffprobe -v error -threads 2 -select_streams v:0 -count_frames -show_entries stream=codec_name,width,height,nb_read_frames -of csv=p=0 out.ts
```

通过 SSH 传入临时监测命令，不安装测试脚本。轮询 /proc/PID/stat 的 utime、stime 与 RSS，CPU 按整机归一化。从输入 PT96 记录不同时间戳的首包到达时间。从输出 TS 提取 PES，解析 HEVC 第一个 VCL NAL 类型。逐包检查 RTP v2、PT 33、序号、188 字节对齐和 0x47，同步统计视频 PID 257 的连续计数及 PES 起始间隔，提取 TS 后离线解码。快照使用 VLC 原生接口，比较解码像素哈希。间隔为抓包墙钟时间，不能单独证明显示冻结或全程无卡顿。每轮独立记录失败、退出方式和非零异常。

### 21 RKMPP eth0 sdk RTP H.264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

本轮功能验证通过。供源 120.101 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 2036202、2036213、2036205、28396、2045199、2566827。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 4.366 11218944 28622848 28622848。

出口 73612 包，数据报/视频跨度 137.183/120.03 秒，最大 RTP 1328 字节，序号缺失/回退 0/0，TS 同步或结构异常 0，视频 CC 跳变 0，抓包内核丢弃 0。最大数据报/PES 间隔 70.49/410.21 ms。遇阻/过期未提交/迟提交 0/0/0。解码 hevc,1280,720,3499，错误日志 0 行，停滞计数 未报。匹配分辨率快照 3 张，像素哈希 58AE3B0B3573、883D86EB2D36、128FA7429BE6。
有线输入 35136 包，15 次非顺序到达，按序号去重后没有丢包。最大相邻不同时间戳首包间隔 683.09 ms，媒体时间前进 40 ms。最长视频间隔开始前 311.38 ms 已出现该输入间隔，随后分支队列达到 9/9 并请求 IDR。

### 21 RKMPP wlan0 sdk RTP H.264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

诊断记录，未计为完整通过。供源 120.101 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 2565844、2565847、2565846、5380、2581391、2566827。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 1.975 11493376 28737536 28737536。

出口 74440 包，数据报/视频跨度 136.928/120.029 秒，最大 RTP 1328 字节，序号缺失/回退 183/0，TS 同步或结构异常 0，视频 CC 跳变 1，抓包内核丢弃 0。最大数据报/PES 间隔 505.44/508.47 ms。遇阻/过期未提交/迟提交 33/183/0。解码 hevc,1280,720,3505，错误日志 1 行，停滞计数 未报。匹配分辨率快照 3 张，像素哈希 39343187DFF1、6A7EE12466BD、06C261069B0D。
输入无缺号，最大帧首包间隔 681.74 ms，此时媒体时间只前进 46 ms。唯一出口空洞持续 505.44 ms，缺 183 包，预约过期 173 包、等待可写超期 10 包。恢复后 0.4 ms 首个新 PES 的 HEVC VCL 类型为 1，407 ms 后才出现类型 19 的 IDR；离线解码报 Could not find ref with POC 52。队列在恢复后约 226 ms 报满。

### 21 RKMPP lo sdk RTP H.264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

诊断记录，未计为完整通过。供源 120.1 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 2565533、2565884、2565881、2565568 (runuser 2565562)、2581412、2566827。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 1.574 11505664 29011968 29011968。

出口 9463 包，数据报/视频跨度 136.863/120.029 秒，最大 RTP 25580 字节，序号缺失/回退 0/0，TS 同步或结构异常 0，视频 CC 跳变 0，抓包内核丢弃 0。最大数据报/PES 间隔 67.85/462.34 ms。遇阻/过期未提交/迟提交 0/0/0。解码 hevc,1280,720,3506，错误日志 0 行，停滞计数 未报。匹配分辨率快照 3 张，像素哈希 3b03db5389b3、34cc0be9d179、e44080ce8e05。 VLC 报文截断 1 次。
输入无缺号，最大帧首包间隔 681.83 ms，媒体时间前进 46 ms。最长输出视频间隔开始前 276.08 ms 已出现该输入间隔，出口无缺号。未复现历史 3.3 秒间隔。

### 22 RKMPP wlan0 cli RTP H.264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

诊断记录，未计为完整通过。供源 120.103 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 2597572、2597576、2597574、27252、2612450、2598406。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 2.424 13983744 29896704 29896704。

出口 73750 包，数据报/视频跨度 133.331/120.014 秒，最大 RTP 1328 字节，序号缺失/回退 5/0，TS 同步或结构异常 0，视频 CC 跳变 1，抓包内核丢弃 0。最大数据报/PES 间隔 80.69/322.2 ms。遇阻/过期未提交/迟提交 39/5/0。解码 hevc,1280,720,3489，错误日志 0 行，停滞计数 2。匹配分辨率快照 3 张，像素哈希 7EFF62C31F84、3189E9439014、B5181D18CF4D。
输入 3011 个连续时间戳段，未见序号缺失，最大帧首包间隔 351.77 ms。无线唯一缺口 5 包，与过期计数一致，视频 CC 跳变一次。恢复后首个新 PES 在 4.8 ms，HEVC VCL 类型 1，665.4 ms 才出现类型 19。15:31:28.739 过期前一次队列恢复请求在 28.316，之后下一次在 29.098。没有解码错误，不能据此假定每次过期都会破坏参考链。

### 23 Windows e8ca5dc3 共享链路

Windows VS2026 Release 全量重建。CLI PID 38192，dumpcap 9016，VLC 12528，FFmpeg 34344。工作目录下的 out/acceptance 记为 $a，实际命令如下。

```text
C:/Users/ROG/.codex/worktrees/realtime-camera-scheduling/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe --media-id e8ca5dc3-win --input-type rtp --video-rtp-url rtp://127.0.0.1:61988 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 60000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-codec hevc --width 1280 --height 720 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42998 --egress-capacity-bps 50000000 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/e8ca5dc3-win.sdp
D:/VideoLAN/VLC/vlc.exe --intf=qt --no-one-instance --extraintf=rc --rc-quiet --rc-host=127.0.0.1:63388 --snapshot-format=png --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=r218-23-eth0- rtp://@127.0.0.1:42998
D:/Wireshark/dumpcap.exe -i \Device\NPF_Loopback -f "udp and (dst port 61988 or dst port 42998)" -a duration:135 -w D:/Code/MyCode/MediaTranscode/out/acceptance/e8ca5dc3-win.pcapng -q
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -rtsp_transport tcp -timeout 5000000 -i rtsp://192.168.110.232:15104/rtp/34020000001320000071_34020000001320000071 -map 0:v:0 -an -t 120 -c:v copy -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61988?pkt_size=1200"
D:/Wireshark/tshark.exe -r D:/Code/MyCode/MediaTranscode/out/acceptance/e8ca5dc3-win.pcapng -d udp.port==42998,rtp -q -z rtp,streams
```

FFmpeg 2999 帧 120.04 秒。出口 60341 包，缺号 0，最大包间隔 67.335 ms，抓包丢弃 0。三张 VLC 1280×720 原生快照像素哈希 416792AB3A0B、4593B71EB076、A543CA718956。CPU 整机均值 0.619%，工作集采样 186871808 至 188809216 字节，errors=0、stalledIntervals=3。停源后交互终端 Ctrl+C 返回 1，未得到 CLI 最终退出报告，不计为正常停止或丢包恢复通过。VLC 按 PID 清理。

### 24 Windows e8ca5dc3 已有 IDR 对照

沿用 23 的命令，媒体标识和文件名改用 e8ca5dc3-win2，快照前缀 r218-24-eth0-。独立隐藏控制台的 CLI PID 17484，FFmpeg 37184，VLC 37292，dumpcap 10964。源 3000 帧 120.05 秒。校验进程名和 media-id 后 psutil 暂停 CLI 150 ms 并恢复，仅用于激发原截止超时。源结束后向独立控制台发送 CTRL_C_EVENT，CLI 报 caller_stop，进程退出 0，VLC 按 PID 清理。

出口 57651 包，抓包丢弃 0，最大包间隔 152.496 ms。过期 11，与 RTP 序号 32196 跳到 32208 一致。tshark 解码 42998 为 RTP，读取 frame.time_relative、rtp.seq、rtp.payload。22.278425 秒的 32211 为缺口后首个新视频 PES，依次含 VPS/SPS/PPS/SEI 及 0x26 0x01（类型 19 IDR），未再缺号。video_loss_recovery_requests=0 符合有完整 IDR 时无需再请求的边界，不证明请求路径。三张 VLC 1280×720 像素哈希 3941F6E9B0FA、6062EFE46E22、5020FF692E07。CPU 整机均值 0.461%，工作集采样 186519552 至 188751872 字节，errors=0、stalledIntervals=2。

### 26 Windows e8ca5dc3 两次发送暂停

沿用 23 命令，媒体标识及输出前缀 e8ca5dc3-win26，VLC 前缀 r218-26-eth0-。CLI 36916、dumpcap 13576、FFmpeg 36396、VLC 37592。按 24 方法暂停本轮 CLI 两次各 150 ms，源 2997 帧 120.04 秒，结束后独立控制台 CTRL_C_EVENT，CLI caller_stop 退出 0。CPU 整机均值 0.506%，工作集采样 188014592 至 188420096 字节，errors=0、stalledIntervals=2。VLC 三张 1280×720 快照像素哈希 40A37BB99182、8E73B2E23FC0、7F9938707C32。

抓包丢弃 0，出口 58219 包，最大间隔 175.486 ms。发送过期 37，恢复请求 2，would_block=0。按 24 方法检索 HEVC IDR 起始码，序号 14319 到 14336 缺 16，28.2625094 秒后于 28.3811009 秒出现 IDR 14440。30310 到 30332 缺 21，61.2298343 秒后于 61.2439184 秒出现 IDR 30353。两次分别相隔 118.59 和 14.08 ms，均从缺口后首包算起，不表示播放器恢复耗时。

### 27 RKMPP wlan0 cli RTP H.264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

诊断记录，未计为完整通过。供源 120.103 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 2742420、2742423、2742422、31028、2757846、2743734。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 2.634 14467072 30425088 30425088。

出口 72755 包，数据报/视频跨度 134.729/119.857 秒，最大 RTP 1328 字节，序号缺失/回退 3/0，TS 同步或结构异常 0，视频 CC 跳变 1，抓包内核丢弃 0。最大数据报/PES 间隔 71.74/260.8 ms。遇阻/过期未提交/迟提交 34/3/0。解码 hevc,1280,720,3468，错误日志 0 行，停滞计数 2。匹配分辨率快照 3 张，像素哈希 B6901AEBC43C、58920A6A9FF7、4DAC2B9C4F8B。发送恢复请求 1 次。
候选 e8ca5dc3，输入无缺号，最大到达间隔 304.22 ms，对应媒体时间增量 43 ms。出口 23911→23913、24870→24873。按 PID 257 组装 PES 检索首个 VCL，缺口后首包至下一类型 19 分别为 1711.6、92.7 ms。仅一次视频 CC 跳变，未捕获被丢弃包内容，不能将第一处直接归为视频损失。15:59:37.877 过期，15:59:37.935 编码器请求帧内刷新。缺口后持续出流 57.713 秒。

### 28 RKMPP eth0 sdk RTP H.264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

诊断记录，未计为完整通过。供源 120.101 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 2156497、2156514、2156509、34700、2166154、2764442。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 4.387 10670080 27951104 27951104。

出口 73083 包，数据报/视频跨度 134.247/119.933 秒，最大 RTP 1328 字节，序号缺失/回退 0/0，TS 同步或结构异常 0，视频 CC 跳变 0，抓包内核丢弃 0。最大数据报/PES 间隔 78.34/574.08 ms。遇阻/过期未提交/迟提交 0/0/0。解码 hevc,1280,720,3450，错误日志 0 行，停滞计数 未报。匹配分辨率快照 3 张，像素哈希 30B903829C35、86D8A5BEE835、7589147B3446。发送恢复请求 0 次。
候选 e8ca5dc3。入口缺号 61，最大到达间隔 668.08 ms，媒体增量 50 ms。出口连续，入口不完整。

### 28 RKMPP wlan0 sdk RTP H.264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

诊断记录，未计为完整通过。供源 120.101 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 2763594、2763597、2763596、36936、2781248、2764442。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 2.138 11497472 28844032 28844032。

出口 72538 包，数据报/视频跨度 131.197/119.877 秒，最大 RTP 1328 字节，序号缺失/回退 21/0，TS 同步或结构异常 0，视频 CC 跳变 2，抓包内核丢弃 0。最大数据报/PES 间隔 489.41/573.11 ms。遇阻/过期未提交/迟提交 44/21/0。解码 hevc,1280,720,3450，错误日志 0 行，停滞计数 未报。匹配分辨率快照 3 张，像素哈希 60C01FD010CE、ACA6373326D9、AA6F5A9F1AA4。发送恢复请求 2 次。
候选 e8ca5dc3。入口缺号 0，最大到达间隔 667.53 ms，媒体增量 50 ms。四处缺口分别缺 11、1、6、3 包，首包至下一个类型 19 分别 354.8、353.4、221.8、72 ms，前两处共享同一 IDR。最后缺口后持续发送 24.667 秒。

### 28 RKMPP lo sdk RTP H.264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

诊断记录，未计为完整通过。供源 120.098 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 2763473、2763644、2763607、2763476 (runuser 2763475)、2780563、2764442。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 1.74 11423744 28573696 28573696。

出口 9432 包，数据报/视频跨度 137.926/119.881 秒，最大 RTP 25580 字节，序号缺失/回退 0/0，TS 同步或结构异常 0，视频 CC 跳变 0，抓包内核丢弃 0。最大数据报/PES 间隔 67.73/576.7 ms。遇阻/过期未提交/迟提交 0/0/0。解码 hevc,1280,720,3444，错误日志 0 行，停滞计数 未报。匹配分辨率快照 3 张，像素哈希 b80280214e18、bafc0c45232a、5eccf0839117。发送恢复请求 0 次。 VLC 报文截断 1 次。
候选 e8ca5dc3。入口缺号 0，最大到达间隔 667.55 ms，媒体增量 50 ms。VLC 日志 25580 bytes packet truncated (MRU was 1472)。三路同一摄像机均观察到约 668 ms 到达间隔和约 575 ms 视频 PES 间隔，仅无线出口有发送过期，不能将共同间隔归因于发送过期。

### 候选版本与判定范围

2026-12-14 为验证视频过期后请求刷新，使用 e8ca5dc3 版本源码归档，RKMPP 构建及产物目录 /home/tang/mt-camera-e8ca5dc3/build，依赖 /home/tang/ffmpeg-rkmpp-bfe755c0 和 GCC 12.4。第 27 至 29 轮 .229 直接运行构建目录程序，.232 从 /tmp/mt218e65d5-validation/candidate-e8ca5dc3 运行相同候选程序，LD_LIBRARY_PATH 指向 /tmp/mt218e65d5-validation/media-transcode-beta-rkmpp-218e65d5-20261214-portable-aarch64/lib。未替换发布包。第 25 轮板端未启动，不计入结果。

仅共享编码组的视频发送器在视频包过期后等待服务恢复，成功提交普通视频后请求一次刷新，完整 IDR 提交后重新允许请求。组内其他分支也会看到刷新帧。保持已有期限和队列限制。未增加接收端反馈或指定播放器参数，未覆盖合屏。离线解码与 VLC 快照不代表全程无卡顿。

### 29 RKMPP wlan0 cli RTP H.264 720p25 转 MPEG-TS/RTP h264 640×360 30fps 6Mbps CBR

诊断记录，未计为完整通过。供源 120.1 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 2785999、2786183、2786009、12592、2801526、2787253。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 2.713 14368768 29249536 29249536。

出口 69721 包，数据报/视频跨度 132.796/119.933 秒，最大 RTP 1328 字节，序号缺失/回退 94/0，TS 同步或结构异常 0，视频 CC 跳变 9，抓包内核丢弃 0。最大数据报/PES 间隔 69.49/171.48 ms。遇阻/过期未提交/迟提交 53/94/0。解码 h264,640,360,3371，错误日志 8 行，停滞计数 2。匹配分辨率快照 3 张，像素哈希 CD71DF09CB8A、1B3F636D0A86、99217A822550。发送恢复请求 10 次。
入口缺号 0，最后缺口后仍出流 20.944 秒。按 PID 257 组装 PES 检索 H.264 首个 VCL，十处缺口后首包到类型 5 分别 46.9、62.2、65.4、87.5、59.5、94.6、101.2、96.8、95.5、68.9 ms。解码日志含 error while decoding MB 13 20, bytestream -28。刷新无法修复已损坏帧，未判为无损或无卡顿。

### 第 28 轮时序复核

对每个出口先取同一板内最长相邻视频 PES 起点间隔，再读取这两个 PES 的 90 kHz PTS 差值（33 位回绕）。输入列取帧起点最大到达间隔，起点相对该出口间隔起点，单位 ms。

| 出口 | 输入起点偏移 | 输入间隔 | 输出 PES 间隔 | 对应 PTS 增量 |
| --- | ---: | ---: | ---: | ---: |
| eth0 | -139.62 | 668.08 | 574.08 | 574.03 |
| wlan0 | -138.72 | 667.53 | 573.11 | 572.88 |
| lo | -137.25 | 667.55 | 576.70 | 576.69 |

三路输入间隔均覆盖输出间隔的前 528 ms 以上。第 27、29 轮两个最大间隔起点分别相差 23222.44、69117.95 ms，不能套用第 28 轮的对应关系。MediaTsOutputClockGenerator::preparePacket 从 presentationOnMaster 转换 PTS。在 planned_cadence 下，MediaVideoOutputSchedulerNode 使用编码完成时间与准备提前量约束发布时间，并同步移动 PTS/DTS。第 28 轮的间隔已反映在封装时间线上。缺少同一对帧的原始 DTS、编码完成时刻和映射偏移，无法分摊各阶段贡献或归责摄像机。

MediaRealtimeDeploymentPlanner 的 planTsAggregationLimit 还按标称访问单元限制聚合。回环 25580 = 12 + 136 × 188，符合整数 TS 封装。ETSI TS 102 034 V2.1.1 第 139 页图 10 附近的七包建议限定以太网 MTU 1492/1500，不能据此推导回环也必须七包。保留 VLC 截断为互操作风险，不按特定接收端 MRU 改写路径事实。

### 30 Windows 309132b9 首次启动失败

使用第 23 轮四条命令，文件与媒体标识前缀 309132b9-win30，快照前缀 r218-30-eth0-。CLI 37544 返回 -1073741515（0xC0000135），未进入转码。中止本轮 FFmpeg 38188、dumpcap 17680 与 VLC 35892。补入 D:/mabs/local64/bin-video 和 D:/mabs/local64/bin 到子进程 PATH 后 --help 可运行，另起完整验证。

### 31 Windows 309132b9 真实摄像机相邻帧核对

使用第 23 轮四条命令，媒体标识和文件前缀 309132b9-win31、VLC 前缀 r218-31-eth0-，子进程 PATH 前置 D:/mabs/local64/bin-video 和 D:/mabs/local64/bin。CLI 39712、dumpcap 34744、FFmpeg 560、VLC 20284。供源 3008 帧 120.06 秒，源结束后 CTRL_C_EVENT，caller_stop 退出 0。CPU 整机均值 0.520%，工作集采样 187408384 到 188997632 字节，errors=0、stalledIntervals=0。三张 1280×720 VLC 原生快照像素哈希 39FF773F34FC、ACBCDDC1F98F、CD62743D249E。VLC RC 退出后按 PID 清理。

出口 53210 包，缺号、遇阻、过期及抓包丢弃均为 0，最大 RTP 间隔 67.778 ms。调度器序号 91→92 的 packet_pts_ns 和 packet_dts_ns 均为 18286833333333→18287166666666，encoded_ns 3385622800→3410582900，scheduled_ns 3385696300→3417785200，mapped_pts_ns 3909848584→4243181917。取包相隔 24.9601 ms，调度完成相隔 32.0889 ms，映射前后 PTS 增量同为 333.333333 ms。取包时刻指应用收到编码包，不代表硬件内部完成时刻。

tshark 对 61988 和 42998 解码为 RTP，输入 rtp.marker==1 的序号 3154→3167 在 3.5909054→3.6169765 秒，时间戳 1645815283→1645844623，媒体增量 326 ms。输出直接检索 rtp.payload 内 PES 起始码 000001e0，3.6539033→3.9870223 秒，PTS 字段 2388658501→2388676f61，相差 30000 ticks。可见相同量级的上游时间戳跳变，FFmpeg 从 RTSP 转 RTP，未单独证明摄像头原始时间戳或逐帧血缘。该调度间隔未被映射放大，不外推至第 28 轮。

### 32 RKMPP eth0 cli RTP H.264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

诊断记录，未计为完整通过。供源 120.097 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 2258700、2258732、2258717、33592、2267947、2926348。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 4.055 12480512 29302784 29302784。

出口 70413 包，数据报/视频跨度 143.98/119.764 秒，最大 RTP 1328 字节，序号缺失/回退 0/0，TS 同步或结构异常 0，视频 CC 跳变 0，抓包内核丢弃 0。最大数据报/PES 间隔 73.97/1066.79 ms。遇阻/过期未提交/迟提交 0/0/0。解码 hevc,1280,720,3296，错误日志 0 行，停滞计数 4。匹配分辨率快照 3 张，像素哈希 F0005F9076B7、77C44B67921F、7A518ABC896C。发送恢复请求 0 次。
2026-12-14 为核对共享调度器同帧对时间，从 309132b9 git archive 解压到 /home/tang/mt-camera-309132b9/tree，构建及 CLI 产物位于 /home/tang/mt-camera-309132b9/build，沿用命令模板。首次配置选中 /usr/local，检查阻止编译。改正 PATH 后一次 shell 引号错误，随后六项 pkg-config 前缀校验通过，830 项完成，ldd 确认 FFmpeg 全部来自 /home/tang/ffmpeg-rkmpp-bfe755c0/lib。

按抵达顺序累计前向跳号 58，含乱序。单 SSRC 序号 0 至 35099 未回绕，去重收到 35064，净缺 36。最长 PES 间隔起于 16:35:30.354，前 200 和 168 ms 已缺 25631 至 25639 和 25679，收齐后复核仍缺。16:35:30.189 报 window_exceeded，30.236 报 deadline_expired，31.139 恢复完整关键帧，31.146 报 skip_missing_interval。间隔内有 25 个输入时间戳，不代表均可解码。

调度序号 2399→2400，packet_pts_ns 与 packet_dts_ns 均为 9345133333333→9346200000000，encoded_ns 87525688034→88631119464，scheduled_ns 87773057083→88632104441，mapped_pts_ns 88081898120→89148564787。映射前后增量均为 1066.667 ms，实际 PES 起点相隔 1066.79 ms，PTS 增量 1066.67 ms。此处是输入缺包后等待完整关键帧，不能由板端单点抓包区分发源和中间网络。

### 33 RKMPP eth0 sdk RTP H.264 720p25 转 MPEG-TS/RTP hevc 1920×1080 25fps 6Mbps CBR

诊断记录，未计为完整通过。供源 120.103 秒。PID（监测、入口、抓包、VLC、ffprobe、供源控制）为 2283504、2283619、2283518、3816、2299294、2966013。调用方停止 True，退出 0。CPU % 与起末峰 RSS 字节为 4.811 10973184 30019584 30158848。

出口 73848 包，数据报/视频跨度 150.199/120.039 秒，最大 RTP 1328 字节，序号缺失/回退 0/0，TS 同步或结构异常 0，视频 CC 跳变 0，抓包内核丢弃 0。最大数据报/PES 间隔 83.71/520.22 ms。遇阻/过期未提交/迟提交 0/0/0。解码 hevc,1920,1080,2894，错误日志 0 行，停滞计数 未报。匹配分辨率快照 4 张，像素哈希 7217FC03C465、C40527F7EACA、2364A0ECF5CE、B346CA74F975。发送恢复请求 0 次。

2026-12-14，309132b9 归档及依赖同第 32 轮。为验证同编码组生命周期，增量构建 build/libmedia_transcode_beta.a，链接仓库 C 示例。执行 /home/tang/mt-camera-309132b9/build/rkmpp_beta_minimal 192.168.130.229 192.168.96.122，摄像机端口 61884，SSRC 21865330。两个 VLC 沿用模板，6200 对应 RC 63382、前缀 r218-33-eth0-，6204 对应 RC 63383、前缀 r218-33-extra-，抓包过滤三个端口。两路均为 HEVC Main 1080p25、GOP 50、6 Mbps CBR。

监测启动后约 35 秒 add hevc 6204 main，status=0、output_id=2。日志 group_id=1 encoding_segment_id=1 protocol_segment_id=3 action=reused。50 秒 list 双路 RUNNING。93 秒 remove 2，status=0，输出 2 依次进入状态 4、5。99 秒 list 只剩输出 1 RUNNING。6204 的 VLC PID 38980，原生快照 1920×1080 哈希 4AF433735DA4、2836F40264C1。出口 35144 包，视频跨度 57.380 秒，序号缺失、视频 CC 跳变、发送过期均为 0，ffprobe PID 2301631 解码 1394 帧，错误日志 0 行。第二路末个视频 PES 后原路仍发出 854 个视频 PES，持续 35.120 秒。入口序号 0 至 35128 去重收到 35117，净缺 12。确认复用与删除后原路持续，未触发共享组发送过期。
