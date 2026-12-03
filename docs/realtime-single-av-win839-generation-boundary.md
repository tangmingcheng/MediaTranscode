# WIN839 单源 RTP 跨代封口诊断

2026-12-03，Windows Release realtime CLI。首代输入结束时 CLI 自然退出 1，第二代没有输出。此轮未通过。二进制早于最后一项同 SSRC 提前到达修正，不能作为该修正的复验。

## 规格和证据

- 主构建 CLI 修改时间 12:52:02，大小 7,839,744 字节，SHA-256 `CF81B4FECAB6E9E725C46447A2A9E21B2BADE96BFA901F6BDAED7F1B3D53C080`。
- 两次启动同一份 120 秒连续 H.264/AAC 原片，单源双代 RTP/RTCP。输出 H.264 4K30 VBR 8–12 Mbps、AAC、MPEG-TS/RTP。首个 FFmpeg（11900）自然退出 0。CLI（14040）已失败后，按本轮 PID 停止第二个 FFmpeg（14388）。VLC（3048）使用原生 scene 快照和录制。dumpcap PID 34124。
- 12:57:08.545 首个失败来自节点 13 MediaAvStartupCoordinatorNode，错误为 `InvalidArgument: Startup generation boundary requires sealed input and its fully released frozen epoch`。该检查合并了多个前置条件，本轮日志不能区分哪个子条件未满足。AAC 关闭时另报 2 帧仍在队列。
- 线端输出仅一代，共 95,977 个 RTP 数据报，载荷 116,928,104 字节；序号中断 0；27 个 RTCP SR，计数不符 0。两代输入视频包分别 106,671、30,954，音频包分别 5,229、1,491。第二代实际发包不代表通过重入。
- VLC 获得 26 张原生快照。双代运动、跨代 PTS/DTS/PCR、持续 A/V 漂移均未能验收。CLI CPU 均值 1.05%，峰值 5.59%；观测工作集从 158,285,824 增至 300,191,744 字节。
- FFmpeg 严格解码线端首代 TS，AAC 退出 0，H.264 退出 -1094995529；VLC 录像 H.264 退出 0（null 输出提示时间戳非单调），AAC 退出 -1094995529。

## 实际执行命令

```powershell
$p=Start-Process -FilePath 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_Loopback" -f "udp and (dst portrange 42872-42873 or dst portrange 61020-61023)" -a duration:275 -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win839.pcapng -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win839-capture.log' -PassThru

$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win839-vlc.log --extraintf=rc --rc-host=127.0.0.1:42874 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win839-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-win839-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win839-received.ts}}" --sout-keep rtp://@:42872' -WindowStyle Hidden -PassThru

$env:Path='D:/mabs/local64/bin-video;'+$env:Path; $p=Start-Process 'D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe' -ArgumentList '--media-id single-win839 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://127.0.0.1:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp "profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210" --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42872 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win839.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win839-cli.log' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win839-cli-error.log' -PassThru

$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win839-source1.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win839-source1.log' -PassThru

$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win839-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win839-source2.log' -PassThru
```

严格解码分别代入 `composition-win839-g1.ts` 和 `composition-win839-received.ts` 及 `v:0`、`a:0`。

```text
D:/mabs/local64/bin-video/ffmpeg.exe -v error -nostdin -xerror -err_detect explode -threads 4 -i FILE -map 0:STREAM -filter_threads 2 -f null -
```

dumpcap 捕获 240,413 包，接口丢包 0。核对五个 PID 已退出，清除本轮 38 个文件，目录内 WIN839 残留 0，原片保留。
