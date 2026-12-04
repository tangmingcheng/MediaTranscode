# RK855 最终发送器四源 H.264/HEVC RTP 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP

2026-12-04。RK853 增量构建的 3aae26f6，CLI SHA-256 c6cad5e30b7f00e666c59b798655e205bbc9c975c3a30f13a9563ff2f61a0da4。复用 RK849 四路 RTP、固定格、源 2 音频和 50 Mbps 出口。两轮源均自然结束，持续黑屏和静音，重入四格和所选 AAC 恢复，CLI caller_stop 退出 0。四源媒体回归通过。

| 项目 | 测量结果 |
|---|---|
| 进程 | 目标 CLI 2429099、监控 2429100。首轮 FFmpeg 2429097/2429098/28048/24012，第二轮 2439767/2439768/34712/35360。八次退出 0。Windows dumpcap 4812、VLC 31360。 |
| 传输 | 接收网卡 254521 包，抓包丢弃 0；254451 个 RTP、310022528 B，序号中断 0，70 个 RTCP SR 计数吻合，所有 TS 包同步字有效。最大 RTP 间隔 35.1956 ms。发送器 deadline_misses=0、pressure_failures=0。 |
| 输出与内存 | workerErrors=0、stalledIntervals=0、droppedBuffers=0，94938 个编码包全部弹出。八核 CPU 占整机平均 18.786381%、峰值 41.621622%；初始/末次/峰值工作集 68198400/94081024/94113792 B。两代最后的滤后 A/V 相位 6804/15873 ns。 |
| 图载荷背压 | graphPayloadPressureFailures=2，重入期间已在报表出现。源码 MediaGraphPayloadCreditLedger.cpp 在硬边界排入可唤醒 waiter 并返回 WouldBlock 时对此计数。峰值 44355316 B、927 个对象，345958 次预留全部释放。该计数与发送器的压力计数分别报告。 |
| 现场播放 | 59 张 VLC 原生快照。帧 601 四格标准差 18.49/19.41/14.20/13.84；3751 全黑；5701 为 19.01/19.00/14.20/13.98；8701 再次全黑。VLC 报告 42/29/18/17 ms 迟显。 |

## 逐帧与音频

| 项目 | 网卡 TS | VLC 录像 |
|---|---|---|
| H.264 与 AAC 严格解码 | 均退出 0，8493 个视频帧 | 均退出 0，8485 个视频帧；rawvideo 输出提示 DTS 非单调 |
| 全屏黑场（零基帧，不含右端） | [3570,3981)、[7949,8493) | [3570,3981)、[7949,8485) |
| −60 dB 持续至少一秒的静音（秒） | 106.373651–132.678821、251.672200–283.097687 | 106.297415–132.602653、251.596259–282.766440 |
| 视频/音频最大相邻 PTS 间隔 | 33.334/23.223 ms | 40.378/30.267 ms |

各自解码为 128×72 灰度图像，每格与同尺寸原片对齐。第二代四格起点分别为 4336/4336/3981/4041，原片对齐偏移为 +30/+30/+30/+59 帧。每份媒体有 606 个至少六帧间隔（200 ms）的低运动段，600 个落在原片范围内，按 RK832 判据均未发现额外冻结。剩余 6 段跨原片边界。首轮 HEVC 格用于对齐的三个样本中两个选择偏移 −124，一处选择 +124，原片重复纹理使单个样本存在歧义；采用三个样本的中位数。

## 实际命令

目标机从源码根目录开始，依赖环境见 RK848。以下两轮原片与 CLI 均在同一会话内运行。Windows 同时准备 VLC 与网卡抓包；源端按两机约定的开始时间启动，第一轮结束后再等待 30 秒。

```bash
mkdir out/acceptance/rk855 && cd out/acceptance/rk855 && mkfifo control && exec 9<>control
sleep 28
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >s0.out 2>s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >s1.out 2>s1.log & s1=$!
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id composition-rk855 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42878 --sdp output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 <control >cli.log 2>cli-error.log & cli=$!
echo PIDS=$s0,$s1,$cli; (while test -d /proc/$cli; do ps -p $cli -o pid=,pcpu=,rss=; sleep 2; done)>resources.log & mon=$!; echo MON=$mon; wait $s0;echo S0=$?;wait $s1;echo S1=$?;sleep 30
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >re-s0.out 2>re-s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >re-s1.out 2>re-s1.log & s1=$!
echo RE_PIDS=$s0,$s1;wait $s0;echo S0_2=$?;wait $s1;echo S1_2=$?;sleep 20; if [ "$(readlink /proc/$cli/exe)" = "/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli" ];then kill -INT "$cli";fi;wait "$cli"; echo CLI_EXIT=$?

```

```powershell
$p=Start-Process 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 0 -f "udp and (dst portrange 42878-42879)" -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk855.pcapng -a duration:365 -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk855-capture.log' -PassThru; "CAP=$($p.Id)";$cap=$p
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk855-vlc.log --extraintf=rc --rc-host=127.0.0.1:42880 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk855-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk855-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk855-received.ts}}" --sout-keep rtp://@:42878' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk855-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk855-source2.log' -PassThru; $s2=$p; "src2=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk855-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk855-source3.log' -PassThru; $s3=$p; "src3=$($p.Id)"
$s2.WaitForExit(); $s3.WaitForExit(); "exits=$($s2.ExitCode),$($s3.ExitCode)"
Start-Sleep -Seconds 30
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk855-re-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk855-re-source2.log' -PassThru; $s2=$p; "src2=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk855-re-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk855-re-source3.log' -PassThru; $s3=$p; "src3=$($p.Id)"
$s2.WaitForExit(); $s3.WaitForExit(); "exits=$($s2.ExitCode),$($s3.ExitCode)"
```

从网卡按 RTP 顺序提取 TS。网卡及录像分别执行：

```text
D:/mabs/local64/bin-video/ffmpeg.exe -v error -xerror -err_detect explode -threads 6 -i FILE -map 0:v:0 -filter_threads 2 -vf scale=128:72:flags=area,format=gray -fps_mode passthrough -f rawvideo -
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -v info -xerror -err_detect explode -i FILE -map 0:a:0 -af silencedetect=noise=-60dB:d=1 -f null -
D:/mabs/local64/bin-video/ffprobe.exe -v quiet -show_streams -show_packets -show_entries stream=index,codec_type:packet=stream_index,pts_time -of json FILE
```

本机按本轮清单清理 72 个临时文件，残留 0 个；保留连续原片。
