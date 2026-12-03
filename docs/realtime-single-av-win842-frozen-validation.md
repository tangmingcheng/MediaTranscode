# WIN842 冻结版本单源 RTP H.264/AAC 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP

2026-12-03，在 T-ROG 隔离工作树检出 13566891，全量 Release 构建配置与编译退出 0，CLI SHA-256 为 `795698CEE30848259F52941849B0BD716DC63629465DD12FBDB64ABBC117356A`。输入为两次顺序播放的原生 120 秒 1280×720p30 H.264 与 44.1 kHz 双声道 AAC 连续原片。

## 线端与会话结束

- dumpcap 28868、VLC 21500、CLI 34204、FFmpeg 9800/7524。两次源进程均自然退出 0，各输入 106671 个视频、5229 个音频 RTP。抓包退出 0，捕获 424303，丢弃 0。
- 两代分别输出 100529、99822 个 RTP 数据报，合计载荷 244014224 B，序号中断 0，52 个 RTCP SR 的发送计数均吻合。两代代首 token 分别为 1、3601，首三幅 NAL 类型均为 7/8/6/6/5、6/1、6/1。两代线端 H.264/AAC 严格解码四次退出均为 0，VLC 录像视频、音频严格解码也均退出 0。录像转 rawvideo/null 时出现非单调 DTS 提示。
- 跨代 RTP 序号 571→572，线端间隔 134.5342 ms，视频 PTS/DTS 增加 148.200 ms，音频 PTS 增加 134.356 ms，PCR 增加 111.861 ms。每代内部最大视频 PTS 间隔 33.334 ms、音频 23.223 ms。第一代首/末音频 PTS 减视频 PTS 为 +3.011/+13.844 ms，第二代为 0/+35.600 ms。按 30 秒窗口采样每个视频包之前最近音频包的 PTS 差，中位值（毫秒）分别为 55.04/55.04/55.04/55.00、55.06/55.08/55.10/55.08；这是交织顺序观测。
- 两代编码器均报告 received_eof=1。队列最终为零，workerErrors=0，负载预留/释放均为 192988，发送 deadline_misses=0。CLI CPU 整机平均 0.980206%、峰值 4.076087%；初始/最终/峰值工作集 156778496/280961024/307314688 B。
- 两个源进程完成、两代媒体排空。会话继续等待新 SSRC，末次停源后自然退出 1，原始结果为 `NotInitialized: realtime runtime made no progress before timeout`。该结果为 ProgressTimeout；本轮没有整个会话的 source completed 或 caller_stop。

## 画面与声音

VLC 在现场生成 49 张原生快照。播放器报告迟显 45 ms 一次，可能迟显 11 ms 一次。现场观测结束后，按原片、线端 TS 与 VLC 录像的解码顺序将各帧缩至 64×36 灰度。依据代际 PTS 跳变划分录像的第二代。每代在五处各取连续 13 帧，在原片 ±45 帧中按平均绝对差对齐，第一代五处均为 +0 帧、第二代均为 +30 帧。原片连续 6 个间隔内低运动的判定采用 RK833 的 0.25/255 阈值。

| 数据 | 首代 / 第二代帧数 | 各代持续至少 200 ms 的低运动段 | 其中原片不能解释的段 |
|---|---:|---:|---:|
| 网卡 TS | 3600 / 3570 | 22 / 22 | 0 / 0 |
| VLC 录像 | 3600 / 3561 | 22 / 22 | 0 / 0 |

上述低运动段对应原片的最大平均逐帧差分别为 0.0414、0.1772/255。第二代从原片第 30 帧开始，VLC 录像末尾比网卡少 9 帧，这两处画面缺失不计作活动画面冻结。VLC 录像的首代末帧与二代首帧间隔 148.200 ms。音频已严格解码并检查时序，未进行人耳质量评分。

## 实际执行命令

```powershell
$p=Start-Process -FilePath 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_Loopback" -f "udp and (dst portrange 42872-42873 or dst portrange 61020-61023)" -a duration:275 -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win842.pcapng -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win842-capture.log' -PassThru

$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win842-vlc.log --extraintf=rc --rc-host=127.0.0.1:42874 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win842-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-win842-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win842-received.ts}}" --sout-keep rtp://@:42872' -WindowStyle Hidden -PassThru

$env:Path='D:/mabs/local64/bin-video;'+$env:Path; $p=Start-Process 'D:/Code/MyCode/MediaTranscode/out/win842/out/build/x64-release/media_transcode_realtime_video_cli.exe' -ArgumentList '--media-id single-win842 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://127.0.0.1:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp "profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210" --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42872 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win842.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win842-cli.log' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win842-cli-error.log' -PassThru

$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win842-source1.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win842-source1.log' -PassThru

$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win842-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win842-source2.log' -PassThru
```

视频命令分别读取原片、wire1.ts、wire2.ts、received.ts。音频命令分别读取三个 TS。

```text
D:/mabs/local64/bin-video/ffmpeg.exe -v error -nostdin -xerror -err_detect explode -threads 6 -i FILE -map 0:v:0 -filter_threads 2 -vf scale=64:36:flags=area,format=gray -fps_mode passthrough -f rawvideo -
D:/mabs/local64/bin-video/ffmpeg.exe -v error -nostdin -xerror -err_detect explode -threads 6 -i FILE -map 0:a:0 -filter_threads 2 -f null -
D:/mabs/local64/bin-video/ffprobe.exe -v quiet -show_streams -show_packets -show_entries stream=index,codec_type:packet=stream_index,pts_time,dts_time -of json FILE
```

清理 65 个 WIN842 实流临时文件及本轮构建日志，复查验收目录 WIN842 文件 0 个，原片保留。
