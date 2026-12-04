# RK858 新包 C 示例四源 H.264/HEVC RTP 至 720p30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP

从已校验的 3aae26f6 可移植归档独立解包，执行其中的 bin/rkmpp_composition。使用与 RK856b 相同的四个 120 秒源，选中源 2 的音频，固定 2×2。两轮全失源期间输出黑屏和静音，重新发送后四格恢复，调用方停止退出 0。本示例的包后回归通过；同包 CLI 的独立失败见 [RK857](realtime-composition-rk857-unpacked-cli.md)，归档路径和校验见 [打包记录](rkmpp-3aae26f6-package-inventory.md)。

| 项目 | 实测 |
|---|---|
| 进程 | 控制器 2554911，示例 2557977，监控 2557978。首轮 FFmpeg 为 2557975/2557976/34776/35360，第二轮 2569009/2569010/26592/18636，八次自然退出 0。VLC 34988，dumpcap 7492。21 个运行库在 /proc 进程映射中均来自该解包的 lib。 |
| 调用结果 | 第二轮结束后示例仍处于 state=2、completion=0；额外观察 20 秒，核实 PID 对应解包内示例，SIGINT 请求停止。最终 state=4、completion=2、elapsed_ms=289261、encoded=95833、worker_errors=0、deadline_misses=0，进程退出 0。 |
| 资源 | 最终快照 cpu_machine_percent=18.439，rss_bytes=66686976，每 2 秒采样最大 RSS 65124 KiB，两代末滤后 A/V 相位 15873/0 ns。 |
| 网卡 | 248171 包、捕获丢弃 0。248097 个 RTP，301115276 B TS，序号连续，74 个 RTCP SR 的包数与载荷字节数全部匹配，TS 同步字及包长正确。最大 RTP 间隔 36.773 ms。 |
| VLC 原生画面 | 59 张原生快照。帧 601 四格标准差为 18.89/18.90/15.68/31.40，3601 全黑，4801 四格恢复至 25.29/25.29/17.92/16.16，8401 再次全黑。现场报告 51/18 ms 迟显。 |

## 画面与音频

网卡及 VLC 的四次严格音视频解码均退出 0，网卡/VLC 8573/8566 帧；VLC 录像 rawvideo 写出有非单调 DTS 提示。两份媒体均在第 3439 帧出现单帧全黑。两段持续黑屏分别为网卡 [3567,4280)、[8032,8573)，VLC [3567,4280)、[8032,8566)。网卡静音区间 113.199297–142.640181 秒与 261.639025–285.767982 秒；VLC 113.123175–142.563900 秒与 261.563039–285.459592 秒。网卡 PTS（秒）视频 0/285.733333，音频 0/285.744767，最大相邻间隔 33.334/23.223 ms；VLC 视频 0.4/285.823811，音频 0.4/285.836378，最大相邻间隔 40.278/30.166 ms。

按 WIN854 灰度差判据分析两份媒体。第二轮第 4420/4419/4280/4341 帧对应四格首次恢复。源片初始对齐偏移 +33/+33/+204/+180，重入后 +31/+30/+31/+60。每份媒体共 659 个 ≥200 ms 低运动区段，其中 655 段可完整对齐原片，未发现原片连续运动而输出冻结的区段；其余 4 段处于原片边缘。

## 实际命令

源环境同 RK856b。u 为从本次可移植归档独立解包的目录。示例进程清除外部库变量，以相邻 lib 加载。两轮结束后向 VLC RC 42876 发送 stop、quit。

```bash
mkdir out/acceptance/rk858 && cd out/acceptance/rk858
while [ "$(date +%s)" -lt 1796352070 ];do sleep 0.2;done
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61030?rtcpport=61031&pkt_size=1200' >s0.out 2>s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61040?rtcpport=61041&pkt_size=1200' >s1.out 2>s1.log & s1=$!
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT "$u/bin/rkmpp_composition" 192.168.130.229 192.168.96.122 42874 >cli.log 2>cli-error.log & cli=$!
echo PIDS=$s0,$s1,$cli; (while test -d /proc/$cli; do ps -p $cli -o pid=,pcpu=,rss=; sleep 2; done)>resources.log & mon=$!; echo MON=$mon; sleep 5; cp /proc/$cli/maps maps.txt; wait $s0;echo S0=$?;wait $s1;echo S1=$?;sleep 30
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61030?rtcpport=61031&pkt_size=1200' >re-s0.out 2>re-s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61040?rtcpport=61041&pkt_size=1200' >re-s1.out 2>re-s1.log & s1=$!
echo RE_PIDS=$s0,$s1;wait $s0;echo S0_2=$?;wait $s1;echo S1_2=$?;sleep 20; if [ "$(readlink /proc/$cli/exe)" = "$u/bin/rkmpp_composition" ];then kill -INT "$cli";fi;wait "$cli"; echo CLI_EXIT=$?
```

```powershell
$p=Start-Process 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 0 -f "udp and (dst portrange 42874-42875)" -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk858.pcapng -a duration:330 -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk858-capture.log' -PassThru; "CAP=$($p.Id)";$cap=$p
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk858-vlc.log --extraintf=rc --rc-host=127.0.0.1:42876 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk858-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk858-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk858-received.ts}}" --sout-keep rtp://@:42874' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
while([DateTimeOffset]::UtcNow.ToUnixTimeSeconds() -lt 1796352070) {Start-Sleep -Milliseconds 150}
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk858-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk858-source2.log' -PassThru; $s2=$p; "src2=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk858-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk858-source3.log' -PassThru; $s3=$p; "src3=$($p.Id)"
$s2.WaitForExit(); $s3.WaitForExit(); "exits=$($s2.ExitCode),$($s3.ExitCode)"
Start-Sleep -Seconds 30
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk858-re-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk858-re-source2.log' -PassThru; $s2=$p; "src2=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk858-re-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk858-re-source3.log' -PassThru; $s3=$p; "src3=$($p.Id)"
$s2.WaitForExit(); $s3.WaitForExit(); "exits=$($s2.ExitCode),$($s3.ExitCode)"
```

音视频严格解码、PTS 和原片灰度分析命令见 [WIN854](realtime-composition-win854-frozen-validation.md)，输入为本轮网卡提取 TS 和 VLC 录像。采集及解码完成后按本轮清单清理，保留目标 SDK、dist 目录、归档和校验文件。

