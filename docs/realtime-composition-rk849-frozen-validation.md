# RK849 四源固定合屏 H.264/HEVC RTP 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP

2026-12-04，复用 bad30068 的 RK844 CLI（SHA-256 012fdc28d6894c46c35ca37aecdf806ded248f458c5911656a64a204d8cfda38）。两轮各四个原生 120 秒输入，0/1/2 为 H.264，3 为 HEVC，选中源 2 的 44.1 kHz 双声道 AAC。输出连续 2×2 固定格，第二轮重新发送。全失源时输出全黑和静音，重入后四格均恢复。按 RK832 的四源回归项目通过，使用项目内冻结 CLI，r4 交付包保留。

| 现场证据 | 结果 |
|---|---|
| 源、CLI 与控制 | 第一轮 FFmpeg 2238707/2238708/24872/33228，第二轮 2249580/2249581/11384/29480，八次退出 0。CLI 2238709 在所有输入退出后持续运行，额外观测后核对 exe、发送 SIGINT，caller_stop 退出 0；资源监控 2238710。 |
| 输出传输 | Windows dumpcap 27840，无丢包，共 247498 包。出站 RTP 247429，负载 300489988 B，序号中断 0；69 个 RTCP SR 计数吻合。所有 TS 包均为 188 B，首字节 0x47，最大相邻 RTP 间隔 37.397 ms。 |
| VLC 原生画面 | VLC 31748，共 59 张原生快照。以图中四格灰度标准差为观测，帧 601 为 18.60/18.59/16.52/16.11，3901 全黑，5701 为 15.42/15.40/13.73/20.37，8701 再次全黑。VLC 三次报告迟显 45/29/25 ms。 |
| 资源 | 八核进程平均占整机 18.760845%、峰值 36.363636%；初始/最终/峰值工作集 50651136/73932800/73965568 B。workerErrors、stalledIntervals、droppedBuffers、deadline_misses、graphPayloadPressureFailures 与最终载荷字节均为 0。95741 个编码包全部弹出，两代最后一条滤后 A/V 相位 15873/18140 ns。 |

## 解码、音频和画面连续性

| 项目 | 接收网卡 TS | VLC 录像 |
|---|---|---|
| 严格解码 | H.264/AAC 分别退出 0；8565 视频帧 | H.264/AAC 分别退出 0；8559 视频帧，rawvideo 输出提示 DTS 非单调 |
| 全屏黑场（帧序号，从零起，不含右边界） | [3564,4276)、[8022,8565) | [3564,4276)、[8022,8559) |
| −60 dB、至少一秒的静音区间（秒） | 113.298254–142.524014、261.519161–285.489342 | 113.223129–142.447891、261.443129–285.227075 |
| 视频/音频最大相邻 PTS 间隔 | 33.334/23.223 ms | 52.389/42.278 ms |
| 第一视频/音频 PTS，末视频/音频 PTS（秒） | 0/0，285.466667/285.466122 | 0.4/0.4，285.590144/285.603844 |

用 128×72 灰度解码四格，每格 64×36，原片以相同方法缩放。每段有效格在四分之一、中间及四分之三处取连续九帧在原片上匹配，按三个最佳偏移的中位数校准。第二轮四格开始出现的帧分别为 4409/4409/4276/4337，原片偏移为 +30/+30/+30/+59 帧。每份媒体在两代共观察 621 段六个以上相邻帧间隔差 ≤0.75/255 的低运动；616 段可与原片完整对齐，其中无一段对应原片连续六个间隔差 >1.5/255。5 段越过原片首尾，未纳入冻结判定。该阈值只覆盖至少 200 ms 的整格变化。全黑与静音不必同帧开始，所选音频源可早于最后一格视频停止。

## 实际命令

目标机先执行 RK848 记录中的 mtenv、ffenv 和依赖路径设置，随后运行：

```bash
mkdir out/acceptance/rk849 && cd out/acceptance/rk849 && mkfifo control && exec 9<>control
sleep 28
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >s0.out 2>s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >s1.out 2>s1.log & s1=$!
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id composition-rk849 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42878 --sdp output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 <control >cli.log 2>cli-error.log & cli=$!
echo PIDS=$s0,$s1,$cli; (while test -d /proc/$cli; do ps -p $cli -o pid=,pcpu=,rss=; sleep 2; done)>resources.log & mon=$!; echo MON=$mon; wait $s0;echo S0=$?;wait $s1;echo S1=$?;sleep 30
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >re-s0.out 2>re-s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >re-s1.out 2>re-s1.log & s1=$!
echo RE_PIDS=$s0,$s1;wait $s0;echo S0_2=$?;wait $s1;echo S1_2=$?;sleep 20; if [ "$(readlink /proc/$cli/exe)" = "/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli" ];then kill -INT "$cli";fi;wait "$cli"; echo CLI_EXIT=$?

```

Windows 启动独立接收和抓包，两个源并行。第一轮等待约定的两机启动时间，八个源均使用同一连续原片；第一轮结束后等待 30 秒，再启动第二轮。

```powershell
$p=Start-Process 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 0 -f "udp and (dst portrange 42878-42879)" -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk849.pcapng -a duration:365 -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk849-capture.log' -PassThru; "CAP=$($p.Id)";$cap=$p
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk849-vlc.log --extraintf=rc --rc-host=127.0.0.1:42880 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk849-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk849-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk849-received.ts}}" --sout-keep rtp://@:42878' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk849-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk849-source2.log' -PassThru; $s2=$p; "src2=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk849-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk849-source3.log' -PassThru; $s3=$p; "src3=$($p.Id)"
$s2.WaitForExit(); $s3.WaitForExit(); "exits=$($s2.ExitCode),$($s3.ExitCode)"
Start-Sleep -Seconds 30
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk849-re-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk849-re-source2.log' -PassThru; $s2=$p; "src2=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk849-re-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk849-re-source3.log' -PassThru; $s3=$p; "src3=$($p.Id)"
$s2.WaitForExit(); $s3.WaitForExit(); "exits=$($s2.ExitCode),$($s3.ExitCode)"
```

网卡 RTP 去头并核对 TS 同步字；以下命令分别检查网卡 TS 和 VLC 录像，原片按 64×36 缩放作对照。

```text
D:/mabs/local64/bin-video/ffmpeg.exe -v error -xerror -err_detect explode -threads 6 -i FILE -map 0:v:0 -filter_threads 2 -vf scale=128:72:flags=area,format=gray -fps_mode passthrough -f rawvideo -
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -v info -xerror -err_detect explode -i FILE -map 0:a:0 -af silencedetect=noise=-60dB:d=1 -f null -
D:/mabs/local64/bin-video/ffprobe.exe -v quiet -show_streams -show_packets -show_entries stream=index,codec_type:packet=stream_index,pts_time -of json FILE
```

清理 72 个本机临时文件，RK849 文件残留 0 个。清理目标机 13 个临时文件及空目录，保留原片、回退包、r4。
