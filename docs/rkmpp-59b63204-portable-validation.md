# 59b63204 正式便携包四源双轮实流

验收归档为 `media-transcode-beta-rkmpp-59b63204-20261208-portable-aarch64.tar.gz`，SHA-256 `703d6f7e484e612cf1a30a952334a870e0cb622cfb01bc3fc622c5784cb2294f`，源码为 `59b632046ec942b41e98ee2f55227c120ac22f58`。板端为 192.168.130.229；Windows 192.168.96.122 的以太网负责两路输入、Qt VLC 播放及网卡抓包。

## 独立解包 CLI 双轮四源 H.264/HEVC RTP → 3840×2160p30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP

每路完整发送 120 秒 720p30 连续片源。板端两路复制 H.264，Windows 一路复制 H.264/AAC，一路 HEVC NVENC CBR 8 Mbps，选择源 2 音频。北京时间 11:06:50、11:09:20 启动两轮；每轮结束保留全失源观察。板端 CLI 2602890、采样 2602895、控制器 2598163。两轮源 0/1/2/3 分别为 2602885/2602886/23268/6552、2617653/2617654/12724/12740，均自然退出 0。Qt VLC 13316、dumpcap 32068。CLI 从独立解包目录加载 21 个包内动态库。

~~~text
/home/tang/mt229-release-59b63204/unpack/media-transcode-beta-rkmpp-59b63204-20261208-portable-aarch64/bin/media_transcode_realtime_video_cli --media-id packaged-4k --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42878 --sdp output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200'
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200'
D:/Wireshark/dumpcap.exe -i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 0 -f "udp and (dst portrange 42878-42879)" -w D:/Code/MyCode/MediaTranscode/out/acceptance/pk59-cli.pcapng -a duration:385 -q
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/pk59-cli-vlc.log --extraintf=rc --rc-host=127.0.0.1:42880 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=pk59-cli-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=pk59-cli-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/pk59-cli-received.ts}}" --sout-keep rtp://@:42878
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"
~~~

四源重入后，原订阅恢复四格及所选音频。板时 11:11:25.229 请求排空，.480 排空完成，.517 stop.done，caller_stop、退出 0。累计编码推入/弹出 95227/95227，载荷预留/释放 349943/349943；queued、workerErrors、errors、stalledIntervals、droppedBuffers、graphPayloadPressureFailures、deadline_misses 均为 0。整机口径 CPU 平均/峰值 17.799%/34.375%，工作集初始/结束/峰值 66400256/93016064/93048832 B，第一及第二代末 A/V 滤后相位分别为 11339/18141 ns。

| 观测 | 网卡 TS | Qt VLC 录像 |
|---|---|---|
| 严格音视频解码 | 退出 0，8519 帧 | 退出 0，8511 帧 |
| 全黑帧区间，右端不含 | [3600,4363)、[7981,8519) | [3600,4363)、[7981,8511) |
| 低于 −60 dB 静音，秒 | 119.005–145.566、264.562–283.957 | 118.929–145.490、264.486–283.625 |
| 视频 PTS 首末、最大间隔 | 0–283.933 s、33.334 ms | 0.400–283.990 s、55.989 ms |
| 音频 PTS 首末、最大间隔 | 0–283.934 s、23.223 ms | 0.400–284.002 s、45.866 ms |

源标识 0x134282e1。网卡的 244483 RTP、71 RTCP 与发送器实际提交的 244554 报文相符，丢弃 0，RTP 序号连续，71 次 SR 计数全部匹配。296937164 字节 TS 的边界和同步字正确。59 张 VLC scene 原生帧覆盖两代活动和全黑；第二代四格首次活动帧为 4363/4363/4367/4428。录像与线端均按上一轮每格 48×27 灰度的原片比对方法复核，两者各 627 个 ≥200 ms 低运动候选，624 个可完整对齐，均未发现原片持续运动而输出冻结，3 个跨原片边界。VLC 有 7 次迟显，最大 49 ms。
