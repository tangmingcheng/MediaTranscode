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

## 同包重编 C 示例，首次双轮接收证据不完整

正式包头文件、C 示例源码和合并库重编所得程序位于 /home/tang/mt229-release-59b63204/recompiled/rkmpp_composition。两次 C 验收均以参数 192.168.130.229 192.168.96.122 42874 启动。输入和输出为四源 H.264/HEVC RTP → H.264 MPEG-TS/RTP 1280×720p30 VBR 8–12 Mbps、AAC 192 kbps。

首次两轮北京时间 11:12:40、11:15:10，板端示例 2638791，控制器 2630647。首轮源 2638789/2638790/32148/31816，次轮 2653117/2653118/3380/18204，八次均完整发送并自然退出 0。网卡在补测首包前提取 245092 RTP 和 74 RTCP SR，零缺序、74 次 SR 计数全匹配。初始 Qt VLC 32704 在 11:12:39 写出 main exiting 并关闭，原因未查明，录像 0 字节。补启窗口 13476 仅录得 150127024 字节后半段。板时 11:17:15.081 请求排空，.282 完成，.314 stop.done，示例退出 0。worker_errors=0，encoded=95135，RSS 86609920 B，CPU 17.696%。本次未计为完整验收。

## 同包重编 C 示例完整双轮通过

另一独立控制器在 /home/tang/mt229-release-59b63204/c-live-repeat 启动同一受验程序。使用独立 RC 端口和进程句柄，提前 7 秒启动接收。北京时间 11:18:20、11:20:50 开流，板端控制器 2656212、示例 2675370、监控 2675372；源 PID 分别为 2675368/2675369/27920/8996 和 2690457/2690458/28548/3272，八次完整发送 120 秒、退出 0。Qt VLC 30868、dumpcap 30008。

~~~text
/home/tang/mt229-release-59b63204/recompiled/rkmpp_composition 192.168.130.229 192.168.96.122 42874
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61030?rtcpport=61031&pkt_size=1200'
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61040?rtcpport=61041&pkt_size=1200'
D:/Wireshark/dumpcap.exe -i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 0 -f "udp and (dst portrange 42874-42875)" -w D:/Code/MyCode/MediaTranscode/out/acceptance/pk59-c2.pcapng -a duration:320 -q
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/pk59-c2-vlc.log --extraintf=rc --rc-host=127.0.0.1:42886 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=pk59-c2-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=pk59-c2-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/pk59-c2-received.ts}}" --sout-keep rtp://@:42874
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"
~~~

| 观测 | 网卡 TS | Qt VLC 录像 |
|---|---|---|
| 严格音视频解码 | 退出 0，8512 帧 | 退出 0，8503 帧 |
| 全黑帧区间，右端不含 | [3597,4358)、[7980,8512) | [3597,4358)、[7980,8503) |
| 低于 −60 dB 静音，秒 | 119.003–145.496、264.493–283.725 | 118.926–145.419、264.416–283.369 |
| 视频 PTS 首末、最大间隔 | 0–283.700 s、33.334 ms | 0.400–283.723 s、50.922 ms |
| 音频 PTS 首末、最大间隔 | 0–283.701 s、23.223 ms | 0.400–283.746 s、40.800 ms |

正常 Qt VLC 生成 59 张 scene 原生帧，观察到首次四格活动、全黑、同窗口四格恢复及再次全黑。第二代四格首次活动帧为 4358/4358/4365/4426。两份媒体各有 683 段 ≥200 ms 低运动候选，680 段可完整对齐，未发现原片持续运动而输出冻结，其余 3 段跨原片边界。VLC 有一次迟显 49 ms。

源标识 0x28ce8c0e。捕获 245122 RTP 和 74 RTCP，零采集丢弃、零 RTP 缺序，74 次 SR 的包数及字节数与抓包位置全部匹配。297570348 字节 TS 边界及同步字全部正确。发送器确认提交 245196 个数据报，deadline_misses=0。

板时 11:22:55.079 主动停止，.081 请求排空，.082 node 4 codec_drained EOF，.181 完成排空，.247 stop.done。state=4、completion=2、elapsed=289223 ms、encoded=95149、worker_errors=0，退出 0。RSS 85594112 B、平均 CPU 占整机 17.809%，两代末滤后 A/V 相位 9071/15873 ns。
