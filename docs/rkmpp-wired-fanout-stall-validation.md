# .229 有线单输出消费线程背压验证

链路使用标准 120 秒 H.264 RTP 源（SHA-256 `6e0de760672a6b8386b59b22f824de442e2a5ef7594d7b872c6851b64cabca9b`），固定输入 SSRC 1882336693。CLI 通过 RKMPP 解码、RGA 缩放并编码为 HEVC 1080p30 CBR 6000 kbps、GOP 60，输出 MPEG-TS/RTP 至 Windows 有线网卡 192.168.96.122:42870。无音频，A/V 漂移不适用。.229 使用独立便携 CLI 和既有 92aec19 依赖。

```bash
cli=/home/tang/mt229-fanout-bd04353a/bin/media_transcode_realtime_video_cli
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT /opt/mt-tools/arm-gnu-toolchain-15.2.rel1-aarch64-aarch64-none-linux-gnu/bin/aarch64-none-linux-gnu-gdb -q -nx --interpreter=mi2 --args "$cli" --media-id wired-fanout --input-type rtp --video-rtp-url rtp://192.168.130.229:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42870 --sdp single.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 30 --bitrate 6000 --gop 60 --no-audio
/usr/bin/ffmpeg -nostdin -hide_banner -loglevel error -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -ssrc 1882336693 -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61030?pkt_size=1200'
```

```powershell
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --embedded-video --no-fullscreen --network-caching=1000 --extraintf=http --http-host=127.0.0.1 --http-port=63229 --http-password=mt229-local --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=mt229-fanout-bd- --snapshot-format=png --file-logging --log-verbose=2 --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt229-fanout-bd-vlc.log rtp://@:42870
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and udp dst port 42870" -a duration:175 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt229-fanout-bd.pcapng -q
```

辅助脚本创建伪终端，启动 GDB MI 并设置 non-stop 和 mi-async，运行上述 CLI。取得 CLI PID 一秒后启动源；每秒从 ps 采集 CPU、RSS、线程数并向 CLI 写入 `status 1`。从首次报告 running 起 15 秒后执行下列 MI 命令。停住指定线程后查询线程与栈，维持 1.4 秒再继续该线程。源结束后观察八秒，仍未自行退出时发送 SIGINT 并记录。下方 N 来自实际的 breakpoint-hit 事件。

```text
-break-insert -t media::ffmpeg::graph::MediaVideoOutputSchedulerNode::onProcess
-thread-info
-stack-list-frames --thread N 0 5
-exec-continue --thread N
```

## bd04353a 故障对照

候选 SHA-256 为 `77624a92671041c4a0b23a3c41cc440f97fcba8c4e65328c820ba705b3b369ac`；脚本/GDB/CLI/源 PID 1272707/1272811/1272883/1272902，VLC 44000、dumpcap 44112。GDB 线程 23 独占断点，快照为 43 running、1 stopped。14:29:49.111 至 14:29:50.514 期间该线程停顿 1.403 秒。约 0.52 秒后出现 `fanout.pressure output_id=2 edge=17 capacity=17 queued=17 media=unaccepted`。期间编码推入计数 1834→1850→1866→1873→1881→1888。输入时钟在冻结前后均为 SSRC 1882336693。

解除后 CLI 业务输出 1 失败并退役，原始错误为 `MPEG-TS access unit has no transport service window`，remaining_ns=-878197105，未见 fanout.recovered。fanout 内的 output_id 取自内部订阅分支 ID；业务 output_id 由输出控制层分配，二者单独记录。接收 9509 个 RTP 包，唯一 SSRC 0x4b89f164，时长 16.690 秒，首张 VLC 原生截图有画面。没有恢复播放证据。源自然退出 0；CLI 收到观测结束时的 SIGINT 后退出 0。最终 workerErrors=1、编码推入/弹出 1927/1911，八核整机 CPU 平均 2.37%、峰值 9.89%，工作集 27447296→33292288 B。此轮判失败。


## ebe7b7c8 同规格有线背压通过

实际命令沿用上方对照，将 CLI 改为 `/home/tang/mt229-fanout-ebe7b7c8/bin/media_transcode_realtime_video_cli`，窗口、抓包和快照前缀改为 mt229-fanout-final。CLI SHA-256 为 `d85807c9674ffc3451eea179069a0db450fe4b467e4493ac1203edc2bb011daf`。输入原片 H.264 1280×720、30 fps、120.000 秒、平均 8013434 bps，RTP 复制原编码；输出 HEVC 1920×1080、30 fps、CBR 6 Mbps，使用 `h264_rkmpp`、`scale_rkrga`、`hevc_rkmpp`。板端脚本/GDB/CLI/源 PID 为 1332016/1332038/1332065/1332200，Windows Qt VLC 43768、dumpcap 49256。未对生产源码或媒体包施加故障注入。

- **满队列与编码隔离**。GDB non-stop 在视频输出调度器的 onProcess 入口仅停止线程 23，完整快照为 43 running、1 stopped。冻结 1.417 秒内编码推入计数为 1836、1852、1866、1874、1882、1889。冻结开始后约 0.55 秒，`fanout.pressure output_id=2 edge=17 capacity=17 queued=17 media=unaccepted`；解除后 1.297 秒，`fanout.recovered output_id=2 edge=17 capacity=17 queued=1`。业务输出始终沿用 ID 1，观测到 127 次 running、0 次 failed。冻结两侧输入时钟报告 generation=0、SSRC=1882336693。
- **过期工作与随机访问恢复**。MPEG-TS 报 `expired_unpublished_access_units=17`、`missing_reference_access_units=0`，最终没有待发字节。发送器报告 74287 个媒体报文和 31 个控制报文，UDP WouldBlock 0、发送截止错过 0。故障点是编码输出分支队列。接收侧从解除后 +0.10 到 +15 秒的 RTP 单独提取 TS 并严格解码，退出 0，含 7 个 type 19 IDR。第一个独立可解的 I 帧 PES 从 RTP 序号 28925 开始，接收时刻距解除约 1.34 秒。时间换算采用最短 SSH 往返 31.6 ms 试样，Windows 时钟比板端快约 12.716 s。
- **接收与画面**。接收 74287 个 RTP 包，前后唯一 SSRC 为 0x4b89f164，相邻序号缺口 0，首末间隔 127.799 秒。去除 RTP 头后，全流 ffprobe 确认 HEVC 1920×1080、30 fps。整流和恢复窗口均以 `ffmpeg -nostdin -v error -xerror -c:v hevc -i received.ts -map 0:v:0 -f null NUL` 独立离线解码成功。标准 Qt、D3D11VA、无 scene 条件下，冻结前和解除后五张原生快照 SHA-256 前缀依次为 1010df123a6b28a5、a7fd7286dadb2271、1b22b3000e1fee0d、24d6727a74bde425、ca38ec6fbe2132dd、d3d5eb180e30425b。VLC 日志仍记录画面最晚约 1.6 秒，不能推断所有帧均按时显示。
- **停源与主动关闭**。源自然退出 0。八秒后按实际 CLI PID 发 SIGINT，业务输出依次 draining、retired 且无错误，sender stage=finished、CLI end_reason=caller_stop、退出 0，GDB 退出 0。报告未单列 EOF 数量。最终 workers=0、workerErrors=0、errors=0、queued=0、编码推入/弹出均为 14173、droppedBuffers=0；平均/峰值整机 CPU 5.28%/11.48%，工作集 27508736→32583680 B。主动关闭与源自然退出分别计量。

此项通过的范围是固定输入 SSRC、单输出、应用分支满队列后的编码隔离、同一输出恢复和主动关闭。主动淘汰的过期访问单元已计入上述 17 个；没有把它们计为成功交付。验收未使用 .232。

## 4afbe767 双段切源修订后的同规格背压回归

单独运行固定 SSRC 1882336693、H.264 RTP 720p30 8.013 Mbps → HEVC MPEG-TS/RTP 1080p30 CBR 6 Mbps，120 秒，视频 GOP 60。使用双段切源同一二进制 `/home/tang/mt229-lifecycle-4afbe767/bin/media_transcode_realtime_video_cli`（SHA-256 224f8df3bf266b00e1a726b2dff9086d22de0187e2eeeb6d3d15cca5259abece）。GDB、CLI 与 FFmpeg 完整参数沿用本文顶部命令，仅替换 CLI 路径。接收端 Qt 与抓包前缀为 mt229-fanout-latest，抓包时限 200 秒。板端控制脚本 SHA-256 为 3d90fb97bc1901a5ff1d60981ad8a9cae7392e67b814f08992a0059900323c61，脚本/GDB/CLI/FFmpeg PID 为 1562978/1562982/1562994/1563003，接收端 VLC/dumpcap 为 59224/53048。

只停止视频输出调度线程 23，另外 43 个线程均处于 running。冻结 1.403416 秒，编码推入计数依次为 1834、1850、1864、1872、1879、1887。冻结后 0.549 秒记录 fanout.pressure，内部 output_id=2 edge=17 capacity=17 queued=17 media=unaccepted；解除后 1.330 秒相同订阅及边记录 fanout.recovered，queued=1。业务输出保持 ID 1，截止错过 0，过期未发布 AU 18，缺失参考 AU 0。

接收端全流 74267 个 PT33 包均为 SSRC 1267331428，序号连续。解除后首个可独立解码 AU 在 +1.385 秒到达，RTP 序号 28908、PES PTS=2945046000，含 VPS、SPS、PPS、type 19 IDR。解除后 +0.10 至 +15 秒按 RTP 接收时间抽取，严格解码 409 帧；整条流严格解码 3508 帧。命令均为 `D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -nostats -v error -xerror -err_detect explode -progress pipe:1 -threads 4 -c:v hevc -f mpegts -i FILE -map 0:v:0 -fps_mode passthrough -f null NUL`，FILE 分别为 out/acceptance/mt229-fanout-latest-second.ts 与 out/acceptance/mt229-fanout-latest-full.ts。两次退出 0，dup/drop 均 0。恢复后正常 Qt 原生快照在 15:36:53、15:37:14、15:37:36、15:38:01 的 SHA-256 前缀依次为 01B0D7397F621A10、1E5EA900FE036B39、35A2EADA200CBD8F、F4E32A909BF41163。VLC 仍记录约 1.65 秒迟到画面。

源正常退出 0。8.061 秒后主动 SIGINT，CLI 1.096 秒后以 caller_stop 退出 0，GDB 退出 0。业务输出经历 draining、retired；workerErrors=0、errors=0、queued=0，编码推入/弹出均 14173，67464 次图内预留全部释放；整机口径进程 CPU 平均 5.153%、峰值 10.753%，工作集 25571328→30654464 字节。此次通过范围为同一输入 SSRC 下，消费线程短暂停顿后的编码隔离、同一分支恢复和可解码画面。

两轮本机抓包、快照、离线媒体、日志及板端临时控制脚本均已逐项清理，板端核对 CLI、GDB、FFmpeg PID 均已退出。4afbe767 独立候选、既有 ebe7b7c8 回退候选及标准源留存。
