# RKMPP 有线单视频 RTP 跨 SSRC 重入验收

2026-12-07，192.168.130.229（RK3588）采用生产源码 4afbe767，与 [Windows 双段通过记录](windows-single-rtp-lifecycle-validation.md) 对应。新 CLI 位于 `/home/tang/mt229-lifecycle-4afbe767/bin/media_transcode_realtime_video_cli`，SHA-256 为 `224f8df3bf266b00e1a726b2dff9086d22de0187e2eeeb6d3d15cca5259abece`。独立目录沿用 ffmpeg 92aec19 正式便携库；先前的 `/home/tang/mt229-fanout-ebe7b7c8/bin/media_transcode_realtime_video_cli` 仍可直接运行。标准源 SHA-256 为 `6e0de760672a6b8386b59b22f824de442e2a5ef7594d7b872c6851b64cabca9b`。

输入为 H.264 RTP 1280×720、30 fps，原片平均 8013434 bps，源 FFmpeg 直接复制视频；输出 HEVC 1920×1080、30 fps、CBR 6000 kbps、GOP 60，封装 MPEG-TS/RTP。未带音频，A/V 漂移不适用。目的端是 Windows 有线网卡 192.168.96.122。两段源各运行满 120 秒，复用一个 CLI、一个业务输出和同一正常 Qt VLC 窗口；不注入队列压力。

```bash
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT stdbuf -oL -eL /home/tang/mt229-lifecycle-4afbe767/bin/media_transcode_realtime_video_cli --media-id rk229-life --input-type rtp --video-rtp-url rtp://192.168.130.229:45172 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42972 --sdp life.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 30 --bitrate 6000 --gop 60 --no-audio
/usr/bin/ffmpeg -nostdin -hide_banner -loglevel error -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -ssrc "$ssrc" -rtpflags send_bye 'rtp://192.168.130.229:45172?pkt_size=1200'
/usr/sbin/tcpdump -U -n -i lo -B 8192 -s 96 -w input.pcap 'udp dst port 45172'
```

```powershell
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --embedded-video --no-fullscreen --network-caching=1000 --extraintf=http --http-host=127.0.0.1 --http-port=63229 --http-password=mt229-local --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=mt229-life- --snapshot-format=png --file-logging --log-verbose=2 --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/mt229-life-vlc.log rtp://@:42972
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and udp dst port 42972" -a duration:350 -w D:/Code/MyCode/MediaTranscode/out/acceptance/mt229-life.pcapng -q
Invoke-RestMethod -Uri 'http://127.0.0.1:63229/requests/status.json?command=snapshot' -Headers @{Authorization='Basic Om10MjI5LWxvY2Fs'}
```

板端临时控制脚本按顺序启动 tcpdump、CLI，等待一秒后以 SSRC 230001 发流，等待 FFmpeg 自然退出 0 并间隔 12 秒后以 230002 发第二段。另一个线程每两秒向同一 CLI 写入 `status 1` 并采集 ps 的 CPU、RSS 和线程数。第二源退出后观察 12 秒，对 CLI 发送 SIGINT，记录返回码，再结束 tcpdump。脚本 SHA-256 为 `43e2e28cc2a526352647c193672542d332b888dbf2f143d0fd6568543ee37afb`。输入首末 RTP 取自板端 lo 抓包，输出取自接收端有线抓包，跨机对时最短往返 16.7 ms，Windows 比板端快 12.726 秒。

## 实测结果

板端 runner 1535081、tcpdump 1535085、CLI 1535086、两路顺序启动的 FFmpeg 1535113 与 1544833。接收端 VLC 53148、dumpcap 57792。源进程退出到第二进程启动间隔 12.015488 秒。lo 两段各 106671 个 RTP 包，序号连续，内核报告抓包丢弃 0，末包到首包 12.279151 秒。第一代末 RTP timestamp 3319489178，第二源首包 2640031682，实际接受并映射的 AU 为 2640121682。runtime 的 receiver_gap_ns=13268982753，第二代首 PTS=3320683387，比上一代末 PTS=3319489178 增加 1194209 个 90 kHz tick，等于实测 AU 间隔向上取整。输入首包与接受 AU 相差一秒。

同一进程保持 output_id=1，接收端 151908 个 PT33 包全部使用输出 SSRC 1379801990，序号无缺口。按输入第二源首包对时分段，视频 PES 为 3591 + 3570，第二段 89179234 字节、60 个 IDR。上段末输出 PTS=3319488000，新段首 PTS=3320682000。新段第 10 个 AU（PTS=3320709000，RTP 序号 20580）含 VPS、SPS、PPS、IDR_W_RADL，距新段第一个 AU 0.300070 秒。直接从切点另开解码器时，前九个引用旧上下文的 AU 导致 PPS id out of range、Could not find ref with POC 50，退出 1。

```powershell
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -nostats -v error -xerror -err_detect explode -progress pipe:1 -threads 4 -c:v hevc -f mpegts -i out/acceptance/mt229-life-full.ts -map 0:v:0 -fps_mode passthrough -f null NUL
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -hide_banner -nostats -v error -xerror -err_detect explode -progress pipe:1 -threads 4 -c:v hevc -f hevc -i out/acceptance/mt229-life-independent.hevc -map 0:v:0 -fps_mode passthrough -f null NUL
```

全流严格解码 7161 帧，从新段首个完整 IDR 独立严格解码 3561 帧，两次均退出 0，dup/drop 均 0。正常 Qt 原生快照在第二段 15:33:25、15:33:48、15:33:56、15:34:11 的 SHA-256 前 12 位分别为 1073B47D7C3B、B98C7551E054、768E7B82A25B、B6E78355B6F5。15:34:35 源已结束，快照保持尾帧。停源 12 秒后 SIGINT，1.272 秒后 CLI 返回 0，workers/workerErrors/errors 均为 0；两源和 tcpdump 均返回 0。平均整机口径进程 CPU 5.0001%，工作集从 25559040 到 30416896 字节，图内对象与字节均归零，134577 次预留全部释放，未丢弃队列缓冲。本场为纯视频，无音视频漂移值。
