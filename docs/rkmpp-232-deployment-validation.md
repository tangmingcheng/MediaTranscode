# 192.168.110.232 部署与实流验证

2026-12-07，Ubuntu 22.04.4、aarch64、内核 5.10.160、RK3588 EVB1 LP4 V10。设备有 /dev/mpp_service 和 /dev/rga。安装目录为 /opt/media-transcode-beta-rkmpp-bc0a5dda-20261204-portable-aarch64。原发布归档与目标机 /root/mt-bc0a5dda-20261207.tar.gz 的 SHA-256 均为 fb36539ec6b192e00fb3e64d2dc5c17247710447a48a99e6a07ce85328bf3050。解包后 sha256sum -c --quiet SHA256SUMS 成功，示例的 FFmpeg 与 RGA 库解析至包内。

## 单源 H.264 RTP 到 HEVC 1080p30 CBR 6 Mbps MPEG-TS/RTP

工作目录 /tmp/mt232.KeNgc5，source.mp4 为指定 120 秒原片。下列命令中 u 为上述安装目录。板端 CLI PID 1559685、FFmpeg 1559689，Windows VLC 35016。每两秒读取 CLI 的 ps CPU、RSS。

```bash
"$u/bin/media_transcode_realtime_video_cli" --media-id mt232-single --input-type rtp --video-rtp-url rtp://192.168.110.232:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.110.204 --rtp-port 42870 --sdp single.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 30 --bitrate 6000 --gop 60 --no-audio < /dev/null >single.log 2>&1
src(){ ffmpeg -nostdin -hide_banner -loglevel error -re -i source.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.110.232:$1?pkt_size=1200" "${@:2}"; }
src 61030
```

Windows 接收命令如下，四源轮替换 single 为 grid，端口替换为 42874。

```powershell
& D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf dummy --network-caching=1000 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --video-filter=scene --scene-prefix=mt232-single --scene-ratio=300 --sout '#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/mt232-single.ts}}' rtp://@:42870
```

源退出 0，VLC 原生快照有画面。ffprobe 确认 HEVC 1920×1080、30 fps。CLI 末次停源后因 realtime runtime made no progress before timeout 退出 1，workerErrors=1，droppedBuffers=0，编码队列推入和弹出均为 13764。八核整机平均 CPU 2.74%，峰值 4.62%，末次 RSS 32313344 B。接收录像离线解码出现缺失参考帧与非单调 DTS。已证实硬件转码及接收，完整无损播放验收未通过；未采线端包，不能归因为板端。

## 四源 RTP 到 H.264 720p30 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP

板端 C 示例与发送命令如下。三路 H.264 在板端发流，第四路 HEVC 在 Windows 发流。所选音频来自源 2。VLC PID 32484。测试进程之外的设备服务保持运行。

```bash
"$u/bin/rkmpp_composition" 192.168.110.232 192.168.110.204 42874
src 61030
src 61040
src 61020 -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye 'rtp://192.168.110.232:61022?pkt_size=1200'
```

```powershell
& D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.110.232:61050?rtcpport=61051&pkt_size=1200'
```

首次启动 PID 1562264 在准备阶段返回 Initial composition source admission lost clock evidence，退出 1，encoded=0。随后保持源运行并再次启动 PID 1563151，进入运行态。首轮三个板端发送控制进程为 1562265、1562266、1562268，Windows FFmpeg 为 35504。重入三个板端 FFmpeg 为 1565048、1565051、1565049，Windows 为 18856。第二次启动只覆盖首轮源的后段，重入使用完整原片。

VLC 原生快照按四格缩小至 64×36 再统计亮度标准差。帧 301 为 18.5/17.4/16.7/14.5，2401、2701、3001 四格全部为零，3301 恢复为 12.3/12.3/12.3/23.8。仅代表采样时刻。录像为 H.264 1280×720、30 fps 和 AAC 44100 Hz 双声道，silencedetect（-55 dB，至少 12 秒）观察到 59.427302–111.206939 秒静音。四个重入源自然退出 0。重入后锁钟日志出现 generation=2，末次 filtered_phase_ns=2267。

第二轮结束附近，08:44:19 发送器报 scheduled datagram writability wait reached its original deadline，would_block=1、writable_waits=1、deadline_misses=1，已提交 195862 个数据报，压力失败为零。程序在请求 SIGINT 之前自行退出 1，最终 elapsed_ms=233128、encoded=76171、worker_errors=2、rss_bytes=76046336、cpu_machine_percent=10.763。离线严格解码 VLC 录像时 H.264 解码报 Invalid data found when processing input，退出 1，音频时间戳亦有非单调提示。新板已证实四格、黑屏静音与重入恢复；稳定发送、严格解码及正常收尾验收未通过。缺少发送和接收两端同步抓包，未定位接收损坏发生点。
