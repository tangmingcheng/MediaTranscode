# WIN840 单源 RTP H.264/AAC 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP

Windows Release 全量构建配置、编译退出 0，实时 CLI SHA-256 为 `919DB60126173F877F085D498D272B2A531C09187395BD902B78CBEAA3B06DB3`。复用连续 120 秒原片，计划连续运行两代。首代在封口时越过 WIN839 的节点 13，随后下游拒绝控制项，CLI 自然退出 1，双代验收失败。

## 运行结果

- 13:06:54.949，节点 33 MediaScheduledOutputRouterNode 首先报 `InvalidArgument: Scheduled output router rejects an unknown control kind`。13:06:54.950，节点 40 报 `scheduled datagram submit violated physical service spacing`。后者与首错之间的因果关系仍待核对。
- dumpcap 19972、VLC 15008、CLI 3016、FFmpeg 17980/17248。首源自然退出 0；CLI 已失败后结束第二个源。首代视频/音频输入 106671/5229 包，第二代 5137/236 包。编码器仅观察到代 1 首帧 token 1，编码首包 key_flag=1。
- 回环捕获 217843 包，丢弃 0。输出仅一代，100491 个 RTP 数据报，载荷 122416764 B，RTP 序号中断 0，27 个 RTCP SR 计数均吻合。两个相邻 RTP 的最大间隔 34.8661 ms。VLC 得到 25 张原生快照，25 个不同摘要。跨代时间戳和第二代画面未获得。
- 446 次 CPU 采样，进程整机 CPU 平均 1.163602%、峰值 3.674541%；初始/最终/峰值工作集 156880896/282107904/306147328 B，3 个工作线程错误，graph payload 预留与释放均为 96952。
- 线端 TS 严格解码 H.264 退出 -1094995529，提示宏块 87,116 处 bytestream -5；AAC 退出 0。VLC 录像 AAC 严格解码退出 -1094995529，提示 Input buffer exhausted before END element found。首代失败，未取得跨代 A/V 漂移和可独立播放证据。
- 离线提取的初次分段误将抓包纳秒计数当成微秒，生成 94099 个临时分片；改用纳秒门限重新从原始抓包提取完整首代，以上统计和解码均采用重新提取的 TS。

## 实际执行命令

```powershell
$p=Start-Process -FilePath 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_Loopback" -f "udp and (dst portrange 42872-42873 or dst portrange 61020-61023)" -a duration:275 -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win840.pcapng -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win840-capture.log' -PassThru

$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win840-vlc.log --extraintf=rc --rc-host=127.0.0.1:42874 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win840-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-win840-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win840-received.ts}}" --sout-keep rtp://@:42872' -WindowStyle Hidden -PassThru

$env:Path='D:/mabs/local64/bin-video;'+$env:Path; $p=Start-Process 'D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe' -ArgumentList '--media-id single-win840 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://127.0.0.1:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp "profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210" --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42872 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win840.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win840-cli.log' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win840-cli-error.log' -PassThru

$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win840-source1.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win840-source1.log' -PassThru

$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://127.0.0.1:61020?rtcpport=61021&pkt_size=1200&localaddr=127.0.0.1" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://127.0.0.1:61022?rtcpport=61023&pkt_size=1200&localaddr=127.0.0.1"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win840-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win840-source2.log' -PassThru
```

严格解码的 FILE 分别为本轮 wire1.ts 和 received.ts，STREAM 分别取 v:0、a:0。

```text
D:/mabs/local64/bin-video/ffmpeg.exe -v error -nostdin -xerror -err_detect explode -threads 6 -i FILE -map 0:STREAM -filter_threads 2 -f null -
```

VLC 录像 H.264 严格解码退出 0，null 输出报告 DTS 非单调。94099 个离线误分片和其余 39 个本轮产物全部清除，WIN840 实流文件残留 0。保留指定复用原片。
