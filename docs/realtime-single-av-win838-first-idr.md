# WIN838 单源 RTP H.264/AAC 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP

2026-12-03，T-ROG，fea9ec25 的隔离 VS2026 Release 全目标重建成功。两路次序独立的源进程分别发送同一段原生 120 秒 1280×720p30 H.264、AAC 44.1 kHz 双声道，无循环。WIN837 与本轮均带首包身份诊断，使用相同输出规格。两轮间变更为 NVENC 打开时为需代首随机接入的会话启用并核验 forced-idr。

## 代首随机接入

| 输入代 | 首接受帧 token / 编码器 PTS / pict_type | 首编码包的选中 token、返回 token / key_flag / 字节 | 线端前三幅 PTS（秒） | 三幅 AU 的 NAL 类型 |
|---|---|---|---|---|
| 1 | 1 / 93331 / I | 1、1 / 1 / 1566 | −0.007000、0.026333、0.059667 | 7/8/6/6/5；6/1；6/1 |
| 2 | 3600 / 1216390 / I | 3600、3600 / 1 / 52010 | 120.084467、120.117800、120.151133 | 7/8/6/6/5；6/1；6/1 |

两个包记录的输入/输出 token 代和编码器 PTS 均对应本代首个已接受帧。两代中前三个视频 PES 的代内 TS 字节偏移分别为 564/4512/78772、1504/55460/78772；起始 RTP 序号为 8059/8064/8123、42150/42192/42212。两代首 AU 分别 1614 和 52058 B，都比编码器返回包多 48 B。WIN837 的新代首个已接受 token 也是 3600，首编码包标志为非关键帧，且线端首 AU 为 6/1。本轮同代首 token 的 key_flag=1，首 AU 即含 SPS/PPS/IDR。[WIN837 实测](realtime-single-av-win837-first-encoder-packet.md)

按接收 RTP 原始负载划分两代 TS。对每代取从开头到第二个视频 PES 前、以及到第四个视频 PES 前的两个前缀，保留原有节目表、PCR 及交错音频。每个前缀用全新 FFmpeg 解码进程执行严格 framehash，四次退出均为 0、stderr 为空，各输出 1/3/1/3 张 4K 帧。首代首图 SHA-256 为 cbf4921aa347ee2d3b3bc9b4dc81e30f914948a5a19210736bc048df7d43906e，二代为 2a7824c0b91a9ef7934ca06da163a19fa1d2fe6726c114a40f1809d2ad64040f；每代两种前缀首图的哈希相同。两代代首独立播放专项通过。

## 线端、VLC 与末次停流

dumpcap 10088、VLC 32980、CLI 7876、FFmpeg 25444/18504。两轮源与抓包均退出 0，输入每代各 106671 个视频和 5229 个音频 RTP。捕获 422864 个包、丢弃 0。输出 SSRC 693321401，共 198906 个 RTP、242306244 B 负载，序号无断点；58 个 RTCP SR 发送计数均逐个吻合。跨代 42144→42145，墙钟间隔 1.174530 秒；内层视频 PTS/DTS 前进 1.191467 秒、音频前进 1.179067 秒、PCR 前进 1.155117 秒。

VLC 现场产生 50 张原生场景快照。代际输出边界前 1.665 秒、后 3.334 和 9.026 秒均有变化的画面，连续缩略图灰度平均绝对差中位值 14.08/255，最后停源后两张相同。VLC 记录一次画面迟显 45 ms、四次硬解图片分配失败，无超过五秒迟到。约五秒采样一次，短时卡顿和现场音画的持续偏差未直接测量。

整条网卡 H.264/AAC、两代各自的网卡 H.264/AAC 均严格解码退出 0，完整网卡已覆盖两代最后一个 AU；两代分别去掉末 AU 后视频也均退出 0。VLC 录像视频严格解码退出 0（null 封装有两条非单调 DTS 提示），录像 AAC 报 Input buffer exhausted before END element found。CLI 末次停源后自然退出 1，NotInitialized: realtime runtime made no progress before timeout，AAC 编码器两次关闭各余 2 帧。两代发送队列 purge 分别取消 25 个、1 个已物化但未提交数据报。本轮视频完整解码不能消除此前已复现的随机截尾。CLI 整机平均 CPU 0.896440%、峰值 4.603581%，初始/末次/峰值工作集 156803072/288055296/305729536 B。

## 实际媒体命令

~~~powershell
$p=Start-Process -FilePath 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_Loopback" -f "udp and (dst portrange 42872-42873 or dst portrange 61020-61023)" -a duration:275 -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win838.pcapng -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win838-capture.log' -PassThru
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win838-vlc.log --extraintf=rc --rc-host=127.0.0.1:42874 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win838-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-win838-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win838-received.ts}}" --sout-keep rtp://@:42872' -WindowStyle Hidden -PassThru
$env:Path='D:/mabs/local64/bin-video;'+$env:Path; $p=Start-Process 'D:/Code/MyCode/MediaTranscode/out/win838/out/build/x64-release/media_transcode_realtime_video_cli.exe' -ArgumentList '--media-id single-win838 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://127.0.0.1:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp "profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210" --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42872 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win838.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win838-cli.log' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win838-cli-error.log' -PassThru
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win838-source1.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win838-source1.log' -PassThru
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win838-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win838-source2.log' -PassThru
~~~

FILE 分别对应每代 first1 / first3 前缀。严格整段和分代解码按 STREAM 分别选择 v:0、a:0。

~~~text
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -v error -xerror -err_detect explode -threads 1 -i FILE -map 0:v:0 -f framehash -
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -v error -xerror -err_detect explode -threads 6 -i FILE -map 0:STREAM -filter_threads 2 -f null -
D:/mabs/local64/bin-video/ffprobe.exe -v quiet -select_streams v:0 -show_entries packet=pos,pts_time,size,flags -of json FILE
~~~

确认本轮五个 PID 全部退出，按清单删除 70 个测试产物及隔离树，原片保留。
