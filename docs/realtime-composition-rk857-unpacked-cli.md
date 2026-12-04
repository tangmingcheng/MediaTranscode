# RK857 新包 CLI 四源 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 收尾失败

归档来自目标机 /home/tang/packages/media-transcode-beta-rkmpp-3aae26f6-20261204/dist，SHA-256 为 0be841720de2a3b7e01c9ff2c87f1a4d840deafe163a2e23b35fb3368c2a9726。独立解包后清除外部加载环境。进程映射中 21 个运行库均位于这份解包的 lib 内。四源合屏、失源、重入与音视频输出成功，调用方停止时 CLI 退出 1，本轮整体失败。

| 项目 | 实测 |
|---|---|
| 进程与输入 | 控制器 2514210，CLI 2517754，监控 2517760。首轮 FFmpeg 2517752/2517753/23328/12680，第二轮 2528802/2528803/31728/34204，八次自然退出 0。Windows dumpcap 3256，VLC 2836。 |
| 网卡 | 248044 包，捕获丢弃 0。247980 个 RTP，共 301238040 字节 TS，序号中断 0，64 个 RTCP SR 的包数、载荷字节数均匹配。TS 同步字和边界正确，最大 RTP 间隔 37.761 ms。 |
| VLC | 59 张原生快照。帧 601 四格标准差 27.70/27.70/14.21/14.04，3601 全黑，4801 恢复四格，8401 再次全黑。现场一次 44 ms 迟显。 |
| 资源 | CPU 占整机平均 17.961031%，峰值 34.895833%；工作集初始/最终/峰值 50388992/72073216/72073216 B。workerErrors=1，stalledIntervals、droppedBuffers、graphPayloadPressureFailures、sender deadline_misses、pressure_failures 均为 0。346518 次预留全部释放，95987 个编码包入队、95985 个出队。两代末滤后 A/V 相位 6803/15873 ns。 |

## 首错

第二轮源结束，额外全失源观察 20 秒，校验 PID 与 exe 后发送 SIGINT。CLI 的事件顺序如下。

| 目标机时间 | 事件 |
|---|---|
| 10:38:29.361 | continuous_output_drain stage=requested |
| 10:38:29.362–.367 | node 4 收到 EOF，codec_drained；node 4、5、2 finished |
| 10:38:29.454 | node 94 finished，随后 node 95 MediaScheduledOutputRouterNode 报 NotInitialized: Scheduled output router input closed without typed terminal。其输入 edge 132，producer=94，consumer=95，queued=1，peak=2。输出 edge 137，consumer=99，queued=0，peak=2。 |
| 10:38:29.612–.652 | stop.begin、abort 队列、abort.done state=Aborted；CLI_EXIT=1，无 end_reason=caller_stop。 |

本轮把停止请求与工作线程错误精确关联。该事件序列不能证明目标平台独有，或队列中最后一个对象的类型。

## 画面与音频

严格解码网卡 TS 及 VLC 录像的视频、音频四次均退出 0，VLC 录像 rawvideo 写出报告非单调 DTS。网卡/VLC 帧数 8586/8579。全黑区间网卡为 [3584,4330)、[8044,8586)，VLC 为 [3584,4330)、[8044,8579)。网卡在 115.000159–144.311973 和 263.311859–286.185941 秒静音，VLC 为 114.923469–144.234785 和 263.234762–285.899456 秒。网卡首末视频 PTS 0/286.166667、音频 0/286.162722 秒，最大相邻间隔分别 33.334/23.223 ms；VLC 首末视频 0.4/286.255833、音频 0.4/286.276244 秒，最大间隔 43.922/33.811 ms。

每份媒体中四格分别恢复于第 4430/4430/4330/4391 帧。按 WIN854 灰度/原片对齐判据，两份各有 615 段 ≥200 ms 低运动，其中 611 段可在原片内完整对齐，没有发现原片持续运动而输出冻结的区段。4 段位于原片边缘。

## 实际命令

目标机先按 RK855 设置源流的 mtenv、ffenv 与 LD_LIBRARY_PATH。下方 u 是从本包归档独立解包得到的项目 out/acceptance/rk857-delivery 下同名 portable 目录。两机分别在约定时间开源。未在实流过程中增加 FFmpeg 监视进程。

```bash
mkdir out/acceptance/rk857 && cd out/acceptance/rk857 && mkfifo control && exec 9<>control
while [ "$(date +%s)" -lt 1796351620 ];do sleep 0.2;done
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >s0.out 2>s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >s1.out 2>s1.log & s1=$!
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT "$u/bin/media_transcode_realtime_video_cli" --media-id composition-rk857 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42878 --sdp output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 <control >cli.log 2>cli-error.log & cli=$!
cp /proc/$cli/maps /dev/null 2>/dev/null || true; echo PIDS=$s0,$s1,$cli; (while test -d /proc/$cli; do ps -p $cli -o pid=,pcpu=,rss=; sleep 2; done)>resources.log & mon=$!; echo MON=$mon; sleep 5; cp /proc/$cli/maps maps.txt; wait $s0;echo S0=$?;wait $s1;echo S1=$?;sleep 30
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >re-s0.out 2>re-s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >re-s1.out 2>re-s1.log & s1=$!
echo RE_PIDS=$s0,$s1;wait $s0;echo S0_2=$?;wait $s1;echo S1_2=$?;sleep 20; if [ "$(readlink /proc/$cli/exe)" = "$u/bin/media_transcode_realtime_video_cli" ];then kill -INT "$cli";fi;wait "$cli"; echo CLI_EXIT=$?
```

```powershell
$p=Start-Process 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 0 -f "udp and (dst portrange 42878-42879)" -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk857.pcapng -a duration:330 -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk857-capture.log' -PassThru; "CAP=$($p.Id)";$cap=$p
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk857-vlc.log --extraintf=rc --rc-host=127.0.0.1:42880 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk857-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk857-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk857-received.ts}}" --sout-keep rtp://@:42878' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
while([DateTimeOffset]::UtcNow.ToUnixTimeSeconds() -lt 1796351620) {Start-Sleep -Milliseconds 150}
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk857-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk857-source2.log' -PassThru; $s2=$p; "src2=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk857-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk857-source3.log' -PassThru; $s3=$p; "src3=$($p.Id)"
$s2.WaitForExit(); $s3.WaitForExit(); "exits=$($s2.ExitCode),$($s3.ExitCode)"
Start-Sleep -Seconds 30
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk857-re-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk857-re-source2.log' -PassThru; $s2=$p; "src2=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk857-re-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk857-re-source3.log' -PassThru; $s3=$p; "src3=$($p.Id)"
$s2.WaitForExit(); $s3.WaitForExit(); "exits=$($s2.ExitCode),$($s3.ExitCode)"
```

逐帧/音频解码与 PTS 命令使用 [WIN854 实际命令](realtime-composition-win854-frozen-validation.md)，分别读取本轮网卡 TS 和 VLC TS。各轮失源时仍观察 CLI 自动保持输出。记录首错、指标和 PID 后按本轮清单清理现场。

