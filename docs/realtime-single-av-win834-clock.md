# WIN834 单源双代 TS 节目时钟与现场播放

T-ROG，2026-12-03。以 177495cd 隔离六个 TS 节目时钟原点候选源文件，VS2026 Release 全目标重建成功。本轮未包含后续 a9415190 的 PCR 已提交水位门禁。输入 H.264 720p30、AAC 44.1 kHz 双声道，两个独立进程各发送原生 120 秒源。输出为 3840×2160p30 H.264 VBR 8–12 Mb/s、AAC CBR 目标 192 kb/s、MPEG-TS/RTP。仅以 realtime CLI 验证。

## 结果

- dumpcap 29388、VLC 7764、CLI 20136，FFmpeg 28544/18320。两源自然退出 0；末次停源 CLI 自然退出 1，原错误为 NotInitialized: realtime runtime made no progress before timeout。两个 AAC 实例在关闭时各余 2 帧。CLI 整机平均 CPU 1.173789%、峰值 3.875969%，初始/末次/峰值工作集 156848128/288231424/306593792 B。
- 共捕获 421131 个包，丢弃 0。两代视频/音频各有 106671/5229 个输入 RTP。输出 SSRC 1964263533，197178 个 RTP（两代各 99221/97957），序列号跨代 15752→15753、全程无断点，53 个 RTCP SR 的包数和字节数全部与线端相符。代际 RTP 间隔 1.259986 秒，外层时戳前进 109384/90000 秒。按模展开后视频 PTS/DTS 跨代前进 1.270500 秒，音频 PTS/DTS 前进 1.255133 秒，PCR 前进 1.234180 秒。两代内 PTS、DTS、PCR 均前进。
- VLC 现场每 150 帧输出一张 480 像素宽原生场景快照，共 50 张。首个新代输出包前 1.777 秒和后 3.224、8.966 秒均有有效画面，可见战斗角色动作变化。连续快照灰度平均绝对差中位数 13.98/255。超过 6 秒的采样间隔仅在开播和末次停源，最后两张画面相同。VLC 记录一次迟显 49 ms、四次硬解图片分配失败，没有超过 5 秒的迟到告警。约 5 秒的采样间隔不能排除短冻结或证实持续 A/V 播放偏差。
- 将输出 RTP 按到达顺序剥除头部，按代际间隙独立保存两个 TS 段。网卡 AAC 全程及分段三次严格解码均退出 0。第一代视频严格解码成功；第二代独立探测提示 non-existing PPS 0 referenced，解码报 error while decoding MB 83 63, bytestream -7。完整网卡视频严格解码也报同一宏块错误。VLC 录像视频严格解码退出 0（null 封装器提示非单调 DTS），录像 AAC 严格解码遇 Input buffer exhausted before END element found。线端时钟通过该次观测，完整媒体和末次退出仍有独立问题。

## 实际命令

先后启动抓包、现场 VLC、realtime CLI，第一轮源退出后立即启动第二轮。现场 VLC 使用 scene 原生快照滤镜。

~~~powershell
$p=Start-Process -FilePath 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_Loopback" -f "udp and (dst portrange 42872-42873 or dst portrange 61020-61023)" -a duration:275 -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win834.pcapng -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win834-capture.log' -PassThru
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win834-vlc.log --extraintf=rc --rc-host=127.0.0.1:42874 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win834-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-win834-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win834-received.ts}}" --sout-keep rtp://@:42872' -WindowStyle Hidden -PassThru
$env:Path='D:/mabs/local64/bin-video;'+$env:Path; $p=Start-Process 'D:/Code/MyCode/MediaTranscode/out/win834/out/build/x64-release/media_transcode_realtime_video_cli.exe' -ArgumentList '--media-id single-win834 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://127.0.0.1:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp "profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210" --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42872 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win834.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win834-cli.log' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win834-cli-error.log' -PassThru
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win834-source1.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win834-source1.log' -PassThru
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win834-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win834-source2.log' -PassThru
~~~

严格解码分别以 wire、gen1、gen2、received 替换 FILE，对 v:0、a:0 分别执行。

~~~text
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -v error -xerror -err_detect explode -threads 6 -i D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win834-FILE.ts -map 0:STREAM -filter_threads 2 -f null -
~~~

核对本轮进程已退出，按清单删除 64 个产物并移除隔离树。原 120 秒源保留。
