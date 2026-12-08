# bf96024c 解包后四源双轮实流

.229 的独立解包来自 `media-transcode-beta-rkmpp-bf96024c-20261208-portable-aarch64.tar.gz`，SHA-256 为 `f7ecc23cf7ef54ae1ad8e1cd897455787f4010f122d2ad039ca9542f43722aa3`。Windows 收发使用有线地址 192.168.96.122。每个程序均在同进程内连续经历四源输入、全失源、四源重入及再次全失源。

## 解包 CLI 四源 H.264/HEVC RTP 至 3840×2160p30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP

四源均完整发送指定的 120 秒 1280×720p30 原片。板端两路 H.264，Windows 一路 H.264/AAC 与一路 HEVC 8 Mbps CBR，选择源 2 的音频。两轮计划分别于北京时间 10:33:10、10:35:40 启动。首轮源 PID 按 0 至 3 为 2403112/2403113/28236/27000，次轮 2422374/2422375/17580/18072，八次自然退出 0。板端 CLI 2403114、采样 2403116，运行时有 21 个包内库映射。Windows Qt VLC 9156、dumpcap 26640。

~~~bash
/home/tang/mt229-release-bf96024c/unpack/media-transcode-beta-rkmpp-bf96024c-20261208-portable-aarch64/bin/media_transcode_realtime_video_cli --media-id packaged-4k --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42878 --sdp output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200'
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200'
~~~

~~~text
D:/Wireshark/dumpcap.exe -i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 0 -f "udp and (dst portrange 42878-42879)" -w D:/Code/MyCode/MediaTranscode/out/acceptance/pkg1208-cli.pcapng -a duration:480 -q
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/pkg1208-cli-vlc.log --extraintf=rc --rc-host=127.0.0.1:42880 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=pkg1208-cli-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=pkg1208-cli-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/pkg1208-cli-received.ts}}" --sout-keep rtp://@:42878
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"
~~~

两轮 Windows 源执行同一组指令。录像来自正常 Qt VLC 的 display/TS duplicate，线端 TS 由以太网捕获的 RTP 去头拼接。网卡共 244720 包，捕获丢弃 0；244648 个 RTP、72 个 RTCP SR，源标识 0x134282e1，序号连续，72 个 SR 的包数和字节计数与抓包位置全部匹配。296697088 字节 TS 的 188 字节边界及同步字全部正确，RTP 最大相邻到达间隔 66.079 ms。

| 实测 | 线端 TS | VLC 录像 |
|---|---|---|
| 严格音视频解码 | 退出 0，8626 帧 | 退出 0，8617 帧 |
| 连续全黑帧区间，右端不含 | [3613,4464)、[8079,8626) | [3613,4464)、[8079,8617) |
| 连续静音低于 −60 dB，秒 | 119.966–148.817、267.803–287.509 | 119.889–148.740、267.727–287.178 |
| 视频 PTS 首末、最大间隔 | 0–287.500 s、33.334 ms | 0.400–287.524 s、54.689 ms |
| 音频 PTS 首末、最大间隔 | 0–287.486 s、23.223 ms | 0.400–287.555 s、44.578 ms |

60 张 VLC scene 原生帧覆盖四格活动、全黑和四格恢复。第二代四格恢复起点为 4465/4466/4464/4525。VLC 报 5 次迟显，最大 46 ms。两份解码画面各有 626 个持续至少 6 个帧间隔的低运动候选；622 个可在原片内完整对齐，未出现相应原片持续运动而输出冻结，另 4 个跨原片边界。对照统一缩放为每格 48×27 灰度，逐帧平均绝对差低于 0.70 形成候选，对齐区间的原片平均差超过 2 才记作额外冻结。

调用方主动停止，CLI 报 caller_stop、退出 0。发送确认 244720 报文、deadline_misses=0。workerErrors、errors、stalledIntervals、droppedBuffers 均为 0，encodedPackets 推入/弹出均 96420，载荷预留/释放均 369690。graphPayloadPressureFailures=4。平均/峰值进程 CPU 占整机 17.612%/38.624%，RSS 46673920→68665344 B，两代末滤后 A/V 相位 22675/18141 ns。

## 同包重编 C 示例四源 H.264/HEVC RTP 至 1280×720p30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP

**主动停止失败。** 4 个输入在两轮均完整发送、自然退出 0。四格活动、全失源黑屏静音及重入恢复均有线端和正常 Qt VLC 证据。第二轮全失源后 caller_stop 触发 `encoded audio canonicalizer required input closed before a buffer was available: encoded`，error=7、stage=9，output 1 先 failed 后 retired。示例退出 1，因此该包的 C 合屏验收未通过。

Windows 两轮启动时刻为北京时间 10:39:00、10:41:30。板端控制器 2436414、示例 2441864、采样 2441866，进程映射了 26 个包内库。首轮源 PID 2441862/2441863/30104/5392；第二轮 2455255/2455256/22208/12844。Windows Qt VLC 11700、以太网抓包 11172。板端使用同一原片和上段两条视频 FFmpeg 命令，将回环地址改为 192.168.130.229，源 2/3 仍由 Windows 提供。

~~~text
/home/tang/mt229-release-bf96024c/recompiled/rkmpp_composition 192.168.130.229 192.168.96.122 42874
D:/Wireshark/dumpcap.exe -i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 0 -f "udp and (dst portrange 42874-42875)" -w D:/Code/MyCode/MediaTranscode/out/acceptance/pkg1208-c.pcapng -a duration:370 -q
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/pkg1208-c-vlc.log --extraintf=rc --rc-host=127.0.0.1:42876 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=pkg1208-c-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=pkg1208-c-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/pkg1208-c-received.ts}}" --sout-keep rtp://@:42874
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"
D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"
~~~

输出 `four-source-composition`，业务 output_id=1，SSRC 0x28ce8c0e，PT33。捕获 245788 包、丢弃 0；245716 个 RTP、72 个 SR，所有 SR 计数与抓包位置匹配，RTP 序号连续，最大间隔 38.064 ms。298386456 字节 TS 边界及同步字均正确。

| 实测 | 线端 TS | VLC 录像 |
|---|---|---|
| 严格音视频解码 | 退出 0，8490 帧 | 退出 0，8483 帧 |
| 连续全黑帧区间，右端不含 | [3582,4339)、[7960,8490) | [3582,4339)、[7960,8483) |
| 连续静音低于 −60 dB，秒 | 118.518–144.823、263.806–283.005 | 118.441–144.746、263.730–282.696 |
| 视频 PTS 首末、最大间隔 | 0–282.967 s、33.334 ms | 0.400–283.057 s、55.345 ms |
| 音频 PTS 首末、最大间隔 | 0–282.982 s、23.223 ms | 0.400–283.073 s、45.233 ms |

62 张 VLC scene 原生帧覆盖两轮四格运动及黑场。第二代四格起点为 4339/4340/4345/4405。VLC 有 1 次迟显 48 ms。两份解码画面各有 669 个低运动候选，666 个在原片内完整对齐，有效区间未检出额外冻结，其余 3 个跨原片边界。板端运行 289169 ms，状态 5、completion=2、worker_errors=1、encoded=94922，RSS 93765632 B、进程 CPU 占整机 17.909%。
