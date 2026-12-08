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
