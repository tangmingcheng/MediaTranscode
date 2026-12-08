# 正式归档 59b63204 的单路转码与动态增删 C 示例

测试使用 192.168.130.229 上从正式 tar.gz 新解包的程序。源码版本 59b632046ec942b41e98ee2f55227c120ac22f58，归档 SHA-256 703d6f7e484e612cf1a30a952334a870e0cb622cfb01bc3fc622c5784cb2294f，SDK 合并静态库 SHA-256 2ea1a202477d57c0ddc252fe914deaf9672df87943a67b4172500cca7e0f6292。用同包头、静态库、动态库重新编译的三个 C 示例均成功链接。实流调用下面的新解包目录，清除 LD_LIBRARY_PATH、LD_PRELOAD、LD_AUDIT。

```bash
u=/home/tang/mt229-release-59b63204/unpack/media-transcode-beta-rkmpp-59b63204-20261208-portable-aarch64
/usr/bin/ffmpeg -hide_banner -nostdin -loglevel error -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?pkt_size=1200'
/usr/sbin/tcpdump -i any -U -n -w wire.pcap 'udp and dst host 192.168.96.122 and (dst port 6200 or dst port 6204 or dst port 42982)'
```

两轮均使用同一 120 秒 H.264 720p30 源，平均 8013434 bps，SHA-256 为 6e0de760672a6b8386b59b22f824de442e2a5ef7594d7b872c6851b64cabca9b。为视频单流，A/V 漂移不适用。

## 单路 H.264 RTP 720p30 8.013 Mbps → HEVC MPEG-TS/RTP 1080p30 CBR 6 Mbps

```bash
"$u/bin/realtime_beta_c" packaged-single 192.168.130.229 61884 h264 96 90000 192.168.96.122 42982 hevc 1920 1080 30 1 60 cbr 6000000 50000000
```

```powershell
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --embedded-video --no-fullscreen --network-caching=1000 --extraintf=http --http-host=127.0.0.1 --http-port=63271 --http-password=mt229-local --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=mt229-59b6-single- --snapshot-format=png --file-logging --log-verbose=2 --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt229-59b6-single-vlc.log rtp://@:42982
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -nostats -v error -xerror -err_detect explode -progress pipe:1 -threads 4 -c:v hevc -f mpegts -i out/acceptance/mt229-59b6-42982.ts -map 0:v:0 -fps_mode passthrough -f null NUL
```

板端两项控制器 PID 2681629；单路抓包/示例/源 PID 2704347/2704348/2704547，接收端 Qt VLC 13276。板端出口抓包 76554 个 PT33 包，SSRC 1365298864，序号连续，内核丢弃 0。11:23:46、11:24:27、11:24:59 的 Qt 原生快照 SHA-256 前缀 DCEE8BAFEE021CB9、ED7748ECD2BAA03A、160F52FEE438439D；VLC 报告 50 ms、17 ms 迟显。源退出 0，8 秒后 SIGINT，约 1.02 秒后示例退出 0。末状态 COMPLETED、queued=0、dropped=0、发送超期 0，单核口径平均 CPU 38.93%、工作集 30556160 B。 实际映射 21 个包内库。全流严格解码 HEVC Main 1920×1080p30 共 3596 帧，退出 0，dup/drop 均 0。

## 动态增删 H.264 RTP 720p30 8.013 Mbps → HEVC/H.264 MPEG-TS/RTP 1080p25 CBR 6 Mbps

```bash
"$u/bin/rkmpp_beta_minimal" 192.168.130.229 192.168.96.122
```

板端抓包/示例/源 PID 2717478/2717479/2717524。初始 HEVC 输出 RUNNING 后执行 `list` 和 `add h264 6204 baseline`。add 返回 status=0、output_id=2；在 RUNNING 通知后再次 list，得到 1、2 均为 output_state=3。执行 `remove 2`，返回 status=0、output_id=2；同一 ID 的 RETIRED 事件为 output_state=5、error=0，随后 list 仅返回初始输出 1，仍为 RUNNING。

| 目的端口 | 解码格式和帧数 | RTP 包数 / SSRC | Qt 原生快照 SHA-256 前缀 |
|---|---|---|---|
| 6200 | HEVC Main，1920×1080p25，2996 帧 | 75879 / 1140763688 | 2F8170A892F2E28C、B89EC87DAC26C054、B79668FF22482EA9 |
| 6204 | H.264 Constrained Baseline，1920×1080p25，1588 帧 | 39937 / 446081819 | 24F7232B87D03C42、35FB307D47E412C9 |

Windows VLC 命令与单路示例相同，两窗的接收端口/HTTP 端口/文件前缀分别为 6200/63273/mt229-59b6-dynamic-primary 和 6204/63275/mt229-59b6-dynamic-added；原生 Qt PID 为 24464 和 10636。严格解码使用上节 FFmpeg 命令，输入分别为 mt229-59b6-6200.ts、mt229-59b6-6204.ts，后者使用 `-c:v h264`。两次均退出 0、dup/drop 均 0。两个端口 RTP 序号连续，抓包内核丢弃 0。新增输出发流 63.506 秒，其最后一包之后主路继续发流 52.973 秒，Qt 主路原生快照也有变化。

源自然退出 0，8 秒后 SIGINT，0.466 秒后示例正常退出 0。运行中实际映射 21 个包内库；末快照 queued/drops/errors 均 0，编码推入/弹出 18346/18346，工作集 33460224 B、峰值 33972224 B，平均整机口径 CPU 5.561%。两个 sender 的 deadline_misses 均为 0。

板端两轮源、应用、控制器和本机三个 Qt 窗口均已退出，专用抓包、快照、离线媒体、运行日志及临时媒体控制脚本已逐项清理。原片、正式 SDK、前版 SDK 和独立解包保留；清理后再次核对归档 SHA-256 通过。
