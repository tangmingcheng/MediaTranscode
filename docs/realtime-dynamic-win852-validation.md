# WIN852 Windows 单源 H.264 RTP 动态四输出 H.264/HEVC 1080p25 CBR 6 Mbps TS/RTP

冻结源码 3aae26f64448bc6e86c171119d80ff596a1e4df0，Release 全量重建成功，realtime CLI SHA-256 为 AC3756D401D3754DED276C5346C7A1855B16412776A839DA7BE70980C368CBB1。2026-12-04 在 T-ROG 复验 WIN850 的单源无音频动态输出序列。它覆盖共享出口的三个并发输出、全部撤销及重加。四源拼图由另一项实流覆盖。

## 实测结果

四个 VLC 已分别绑定 42880/42882/42884/42886，PID 12268/29224/26728/7492。FFmpeg 34780 在 CLI 516 监听后开始连续推流，120 秒后自然退出 0。四个输出先后于 09:55:41.303、09:56:03.227、09:56:10.328、09:56:50.269 进入 running。ID 1/2/3 分别于 09:56:27.342、09:56:33.391、09:56:44.952 按指令退休。三个输出同时工作约 17 秒。ID4 持续至源自然结束。裸 RTP 发送命令未启用 BYE，09:57:45.108 ID4 随无进展超时进入 failed，CLI 自然退出 1，错误为 NotInitialized: realtime runtime made no progress before timeout。

| ID / 编码 | sender 提交包数（含控制） | deadline misses | RTP 包数 | 网卡 / VLC 解码帧 | 网卡 / VLC ≥200 ms 低运动区段 |
|---|---:|---:|---:|---:|---:|
| 1 HEVC | 24909 | 0 | 24897 | 1144 / 1137 | 6 / 6 |
| 2 HEVC | 15914 | 0 | 15906 | 732 / 726 | 4 / 4 |
| 3 H.264 | 16865 | 0 | 16855 | 846 / 840 | 6 / 6 |
| 4 HEVC | 27174 | 0 | 27160 | 1251 / 1245 | 9 / 9 |

dumpcap 33464 接收 84862 包，丢弃 0，四路 RTP 序号连续。四条网卡视频的每个 PTS 间隔均为 3600/90000 秒。四份 VLC 录像和四份网卡提取流严格解码退出 0，VLC 原生 scene 快照分别 25/20/20/16 张。64×36 灰度相邻帧平均绝对差 ≤0.25 持续至少 5 个间隔定义为低运动，不能仅凭该计数认定播放卡顿。VLC 录像的 PTS 间隔最小/最大值依次为 −1080/4654、−1800/7056、−3780/8862、540/4734 ticks，四份的 rawvideo 写出阶段均出现非单调 DTS 提示。该差异保留为 VLC 重封装链路的观测。

具体成功包 sequence=12785，scope_attempt_count=2，scope_tat_denied=1，scope_wait_call_total_ns=430600，scope_wait_target_lateness_max_ns=323240，scope_same_invocation_retries=1，scope_worker_reentries=0，scope_granted_count=1，submit_permit_attempts=1。WIN850 的共享 TAT 队首路径本轮确实执行，原期限未放宽，未重现超期退出。该结果仅覆盖本轮负载和时长。CLI 平均占整机 0.600010%，峰值 2.432432%，工作集初始/末值/峰值 72589312/209092608/245002240 字节。最终 workerErrors=1、stalledIntervals=2，对应停源后无进展超时。此链路无音频。

## 实际命令

```powershell
$p=Start-Process 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win852-0-vlc.log --extraintf=rc --rc-host=127.0.0.1:63120 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance/ --snapshot-prefix=dynamic-win852-0-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=100 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance/ --scene-prefix=dynamic-win852-0-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win852-0-received.ts}}" --sout-keep rtp://@127.0.0.1:42880' -WindowStyle Hidden -PassThru; $p.Id
$p=Start-Process 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win852-1-vlc.log --extraintf=rc --rc-host=127.0.0.1:63122 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance/ --snapshot-prefix=dynamic-win852-1-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=100 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance/ --scene-prefix=dynamic-win852-1-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win852-1-received.ts}}" --sout-keep rtp://@127.0.0.1:42882' -WindowStyle Hidden -PassThru; $p.Id
$p=Start-Process 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win852-2-vlc.log --extraintf=rc --rc-host=127.0.0.1:63124 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance/ --snapshot-prefix=dynamic-win852-2-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=100 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance/ --scene-prefix=dynamic-win852-2-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win852-2-received.ts}}" --sout-keep rtp://@127.0.0.1:42884' -WindowStyle Hidden -PassThru; $p.Id
$p=Start-Process 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win852-3-vlc.log --extraintf=rc --rc-host=127.0.0.1:63126 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance/ --snapshot-prefix=dynamic-win852-3-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=100 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance/ --scene-prefix=dynamic-win852-3-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win852-3-received.ts}}" --sout-keep rtp://@127.0.0.1:42886' -WindowStyle Hidden -PassThru; $p.Id
$p=Start-Process 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_Loopback" -q -f "udp portrange 42880-42887" -a duration:180 -w D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win852.pcapng' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win852-capture.log' -PassThru; $p.Id
$env:Path='D:/mabs/local64/bin-video;'+$env:Path; & 'D:/Code/MyCode/MediaTranscode/out/win852/out/build/x64-release/media_transcode_realtime_video_cli.exe' --media-id dynamic-win852 --egress-capacity-bps 50000000 --input-type rtp --output-layout mpegts --output-transport rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:60620 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --rtp-host 127.0.0.1 --rtp-port 42880 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win852.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 25 --bitrate 6000 --gop 50 --no-audio > 'D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win852-cli.log' 2>&1; exit $LASTEXITCODE
$p=Start-Process 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 "rtp://127.0.0.1:60620?rtcpport=60621&pkt_size=1200"' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win852-source.log' -PassThru; $p.Id; $p.WaitForExit(); exit $p.ExitCode
```

依照 running/retired 事件向 CLI 标准输入发送以下实际指令。

```text
add --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42882 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win852-add.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 25 --bitrate 6000 --gop 50
add --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42884 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win852-third.sdp --video-codec h264 --rc cbr --width 1920 --height 1080 --fps 25 --bitrate 6000 --gop 50
remove 1
remove 2
remove 3
add --output-layout mpegts --output-transport rtp --rtp-host 127.0.0.1 --rtp-port 42886 --sdp D:/Code/MyCode/MediaTranscode/out/acceptance/dynamic-win852-readd.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 25 --bitrate 6000 --gop 50
```

对每份网卡提取 TS 与 VLC 录像分别执行，FILE 为本轮对应文件。

```text
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -v error -xerror -err_detect explode -threads 4 -i FILE -map 0:v:0 -fps_mode passthrough -filter_threads 1 -vf scale=64:36:flags=area,format=gray -f rawvideo -
D:/mabs/local64/bin-video/ffprobe.exe -v quiet -select_streams v:0 -show_packets -show_entries packet=pts -of json FILE
```

四个 VLC 经 RC 收到 stop、quit。PID 29224、26728 在录像写完且严格解码后仍存留，核对命令行后按 PID 清理。抓包、录像、快照、SDP 和日志按本轮前缀逐项清理。

