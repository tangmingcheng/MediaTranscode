# RKMPP 正式 SDK 的单路转码与动态输出 C 示例实流

目标机 192.168.130.229，生产版本 bf96024c95d925ebf05600ec7a44964ad0c12d51。正式归档 SHA-256 为 f7ecc23cf7ef54ae1ad8e1cd897455787f4010f122d2ad039ca9542f43722aa3。以下程序均取自该归档的新解包目录。源码示例另用同包头文件、静态库和动态库重新编译链接。板端加载时清除 LD_LIBRARY_PATH、LD_PRELOAD、LD_AUDIT，未切换系统安装。

两项均用 120 秒连续 H.264 1280×720p30 源，平均 8013434 bps，SHA-256 为 6e0de760672a6b8386b59b22f824de442e2a5ef7594d7b872c6851b64cabca9b。源发送命令和目录如下。两项均为纯视频，A/V 漂移不适用。

```bash
u=/home/tang/mt229-release-bf96024c/unpack/media-transcode-beta-rkmpp-bf96024c-20261208-portable-aarch64
/usr/bin/ffmpeg -hide_banner -nostdin -loglevel error -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61884?pkt_size=1200'
/usr/sbin/tcpdump -i any -U -n -w wire.pcap 'udp and dst host 192.168.96.122 and (dst port 6200 or dst port 6204 or dst port 42982)'
```

## 单路 H.264 RTP 720p30 8.013 Mbps → HEVC MPEG-TS/RTP 1080p30 CBR 6 Mbps

```bash
"$u/bin/realtime_beta_c" packaged-single 192.168.130.229 61884 h264 96 90000 192.168.96.122 42982 hevc 1920 1080 30 1 60 cbr 6000000 50000000
/usr/bin/ffmpeg -nostdin -hide_banner -v error -xerror -err_detect explode -threads 6 -c:v hevc -i 42982.ts -map 0:v:0 -vsync 0 -progress pipe:1 -f null -
```

```powershell
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --embedded-video --no-fullscreen --network-caching=1000 --extraintf=http --http-host=127.0.0.1 --http-port=63271 --http-password=mt229-local --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=mt229-bf96-single- --snapshot-format=png --file-logging --log-verbose=2 --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt229-bf96-single-vlc.log rtp://@:42982
```

控制器/抓包/示例/源 PID 为 2468312/2468316/2468317/2468335，VLC 32500。抓包中 76591 个 PT33 数据报使用同一 SSRC 1365298864，序号连续，内核丢弃 0。板端出口抓包解出 1920×1080、30 fps HEVC Main，严格解码 3595 帧、退出 0，dup/drop 为 0。Windows VLC 使用 D3D11VA；10:44:39、10:45:17、10:45:49 原生快照 SHA-256 前缀为 73B10AE09B27794E、20FD0ACE01C5604C、50125C0A0062A211。VLC 有 58/25 ms 迟显。

源自然退出 0，八秒后 SIGINT，约 1.02 秒后进程退出 0，末状态 COMPLETED、queued=0、dropped=0，发送超期 0。21 个包内运行库在实际进程映射中，末次平均单核口径 CPU 40.56%，最高工作集 30232576 B。测试控制器每两秒采样 CPU/RSS，控制脚本 SHA-256 37ca09492495c733bc4ebbd40b9eddd61acb7bf4528715a9a72eb43437976b0c。

## 动态增删 H.264 RTP 720p30 8.013 Mbps → HEVC/H.264 MPEG-TS/RTP 1080p25 CBR 6 Mbps

板端运行 `"$u/bin/rkmpp_beta_minimal" 192.168.130.229 192.168.96.122`。控制器 2483802、示例 2484347、FFmpeg 2484497、tcpdump 2484346。初始 HEVC 为示例原生配置 25 fps、GOP 50。控制器等初始输出 1 的 RUNNING 后发送以下命令。移除使用 add 实际返回 ID，等异步运行状态出现后再继续。

```text
list
add h264 6204 baseline
list
remove 2
list
```

add 返回 status=0、output_id=2。在随后 RUNNING 事件后，list 枚举输出 1、2 均为 output_state=3。remove 返回 status=0、output_id=2；同一 ID 的 RETIRED 事件为 output_state=5、error=0，随后 list 仅列出仍为 RUNNING 的输出 1。新输出接收约 63.236 秒，最后一个报文后主输出又持续约 52.390 秒。

| 目的端口 | 实测编码 | RTP 包数 / SSRC | 严格解码 | Qt 原生快照 SHA-256 前缀 |
|---|---|---:|---:|---|
| 6200 | HEVC Main 1920×1080p25 | 75847 / 1140763688 | 2996 帧 | 342CB7053FEB5791、2A082AC8CB1B81F6、A5D83D9E46B92825 |
| 6204 | H.264 Constrained Baseline 1920×1080p25 | 39698 / 446081819 | 1581 帧 | 1889B0F9DF5A4FC1、25EAE41B6F70DA48 |

两路输出序号连续，板端抓包 115545 个 PT33 包，内核丢弃 0。严格解码命令沿用单路示例，`-threads 4`，按端口分别以 `-c:v hevc -i 6200.ts`、`-c:v h264 -i 6204.ts` 运行，两次均退出 0，stderr 为空、dup/drop 均 0。Windows 端运行两次上方同一 Qt 命令，端口/HTTP 端口/文件前缀分别替换为 6200/63273/mt229-bf96-dynamic-primary 和 6204/63275/mt229-bf96-dynamic-added，PID 分别为 17712、6684。两窗均使用 D3D11VA，分别报告一次 25 ms、21 ms 迟显。

源退出 0，8 秒后 SIGINT，0.466 秒后 C 示例退出 0，事件 state=4、completion=2；末快照推入和弹出编码计数均为 18317，errors/drops/queued 均 0。平均整机口径 CPU 4.606%，工作集峰值 34537472 B。两个发送器收尾 deadline_misses 均为 0。
