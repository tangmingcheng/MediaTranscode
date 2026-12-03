# WIN824 单源 H.264/AAC 双轮 RTP 重入

2026-12-03，T-ROG，独立 Release 工作树基线 2c61d356，使用与主工作树内容一致的 AudioCodecResolverNode.cpp/.h 改动。输入两轮均为同一连续 120 秒 H.264 1280×720p30、AAC 44.1 kHz 双声道原片。输出请求 H.264 3840×2160p30，VBR 目标 8 Mb/s、最高 12 Mb/s；AAC 44.1 kHz 双声道、CBR 目标 192 kb/s，MPEG-TS/RTP。重入验收失败。

## 实际运行

第一轮 FFmpeg 自然退出后立即创建第二个进程，保持 CLI 和 VLC 实例。以下命令按实际启动顺序排列，父 PowerShell 使用 WaitForExit 等待第一轮再启动第二轮。

~~~powershell
$p=Start-Process -FilePath 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_Loopback" -f "udp and (dst port 42872 or dst portrange 61020-61023)" -a duration:260 -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win824.pcapng -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win824-capture.log' -PassThru
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win824-vlc.log --extraintf=rc --rc-host=127.0.0.1:42874 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win824-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win824-received.ts}}" --sout-keep rtp://@:42872' -WindowStyle Hidden -PassThru
$env:Path='D:/mabs/local64/bin-video;'+$env:Path; $p=Start-Process 'D:/Code/MyCode/MediaTranscode/out/win824/out/build/x64-release/media_transcode_realtime_video_cli.exe' -ArgumentList '--media-id single-win824 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://127.0.0.1:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp "profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210" --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42872 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win824.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win824-cli.log' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win824-cli-error.log' -PassThru
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win824-source1.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win824-source1.log' -PassThru
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win824-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win824-source2.log' -PassThru
~~~

## 新代时钟、媒体和失败

- dumpcap PID 21112，VLC PID 30148，CLI PID 12812，两轮 FFmpeg PID 7736、32268。CLI 读超时维持 2000 ms。09:34:27.117 原时钟失效，09:34:27.241 双成员组 generation=2、locked=1。09:34:28.296 首个节点错误为 `AudioEncodeNode: InvalidArgument: Audio encoder packet timeline is discontinuous`。AAC 日志同时有 `Ignoring attempt to flush encoder that doesn't support it`、`Queue input is backward in time`、`2 frames left in the queue on closing`。
- 新代编码器输入样本区间 [47,1071)，实际提交 [0,1024)。编码器最后成功产包和 canonicalizer 最后成功接收均在旧代 [5287936,5288960)，采样率 44100 Hz。没有新代成功映射或已编码出包证据。VideoDecodeNode 新代接受 1 个输入，发布 0 帧。第二代复用终态 access_units=0，产生 3 个 TS 数据报、共 564 B 的 TS 载荷。音视频均未恢复。
- CLI 平均 CPU 为整机 0.988256%，峰值 3.504043%；初始、峰值、结束工作集 154611712、303734784、287735808 B。已提交两轮的内部数据体现编码器跨代时间线冲突，失败先于新代媒体输出，故无新代画面连续性或持续 A/V 漂移结论。

## 线端与 VLC

两轮源均自然退出 0；CLI 自然退出 1，抓包退出 0，驱动报告 323121 包、丢包 0。视频 SSRC 1906350484→1957050203，每轮 106671 个 RTP 包；音频 SSRC 3309727473→3512355669，每轮 5229 包。各源内序号连续，四个 SSRC 分别收到 BYE。首轮音频 BYE 至第二轮首个音频 RTP 为 120.169 ms。输出同一 SSRC 266676204 的 99221 个 RTP 包有一次序号不连续；新代末三包回到初始序号区间，合计仅 564 B TS。按抓包顺序重组 TS 为 120828352 B。

| 采集位置 | 视频 | 音频 |
| --- | --- | --- |
| 回环网卡 | 3570 包，PTS −0.006000–118.960667 秒。严格解码报 H.264 error while decoding MB 74 118, bytestream -5 | 5124 包，PTS −0.002989–118.952833 秒，严格解码成功 |
| VLC 录像 | 3567 帧，PTS 0.400000–119.189656 秒，严格解码退出 0，null 复用器另报两条 DTS 非单调 | 5121 包，最后 PTS 119.212167 秒，严格解码报 AAC Input buffer exhausted before END element found |

VLC 录像为 120326392 B，现场有一次迟显 45 ms。将录像及原片逐帧降采样到 64×36 灰度，以相邻帧平均绝对亮度差不高于 1/255 并持续至少 6 个间隔筛查，83 段候选在原片对应区间均有同样的低运动，原片平均差范围 0.082–0.762/255。录像末帧匹配到原片索引 3566，首轮最后 33 帧未覆盖。60–62 秒 VLC 原生快照显示战斗角色和绿色法阵。第二轮未输出媒体，无法取得第二轮画面或评价其流畅度。

~~~text
D:/VideoLAN/VLC/vlc.exe --no-one-instance -I dummy --ignore-config --no-media-library --vout=dummy --avcodec-hw=none --no-audio --video-filter=scene --scene-format=png --scene-ratio=1 --scene-width=480 --scene-replace --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-win824-verify-60 --start-time=60 --stop-time=62 --play-and-exit file:///D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win824-received.ts
~~~
已清理本轮 13 个临时文件和隔离工作树，保留连续 120 秒原片。
