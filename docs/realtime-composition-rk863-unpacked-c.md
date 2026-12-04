# RK863 解包 C 示例四源 RTP 至 720p30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP

目标机使用 [bc0a5dda 新归档](rkmpp-bc0a5dda-package-inventory.md) 的同一份独立解包。清除外部动态库变量，直接运行包内 bin/rkmpp_composition，进程映射中的 21 个项目运行库都来自该解包。双轮全失源时持续输出黑屏静音，四格和所选源 2 的 AAC 在重新发流后恢复。调用方停止退出 0，本项通过。

| 观测 | 结果 |
|---|---|
| 进程 | 控制器 2757359，示例 2761961，监控 2761962；首轮 FFmpeg 2761959/2761960/7912/29296，第二轮 2772530/2772531/28948/35744，八次自然退出 0。dumpcap 13208，VLC 31280。 |
| 网络 | 捕获 248318 包，丢弃 0。248244 个 RTP，TS 载荷 301332604 B，序号连续，74 个 RTCP SR 计数全匹配，TS 边界和同步字正确。最大 RTP 相邻间隔 37.289 ms。 |
| 收尾与资源 | 额外观察全失源后，校验进程身份再请求 SIGINT，最终 state=4、completion=2、elapsed_ms=289225、encoded=95764、worker_errors=0、deadline_misses=0；退出 0。末次 RSS 69148672 B，CPU 占八核整机 18.179%；每 2 秒采样最大 RSS 67528 KiB。两代末滤后 A/V 相位 2268/15873 ns。 |
| VLC 原生画面 | 59 张原生快照。帧 601 四格灰度标准差 18.95/18.95/17.81/16.30，3601 全黑，4801 四格恢复至 23.44/24.76/17.64/16.10，8401 再次全黑。一次 48 ms 迟显。 |

两份媒体的音频和视频均严格解码退出 0；网卡/VLC 为 8567/8559 帧，VLC 录像 rawvideo 写出有非单调 DTS 提示。两份均在 3439 帧单帧全黑，两段持续全黑为 [3567,4280)，以及线端 [8026,8567)、VLC [8026,8559)。网卡静音 113.305351–142.663311、261.657551–285.559002 秒，VLC 静音 113.229410–142.587166、261.581542–285.227234 秒。网卡首末视频 PTS 0/285.533333、音频 0/285.535778 秒，最大间隔 33.334/23.223 ms；VLC 首末视频 0.4/285.590333、音频 0.4/285.604011 秒，最大间隔 45.311/35.200 ms。

第二轮四格首次恢复发生于 4414/4413/4280/4341 帧。按 WIN854 的 ≥200 ms 逐格灰度低运动判据，并用分布于整轮的 26 个位置和原片对齐。两份媒体各有 660 段，其中 657 段可完整对齐，均未出现原片持续运动而输出冻结；3 段位于原片边缘。该方法不量化更短的现场显示停顿，本轮覆盖两个 120 秒输入周期。

## 实际命令

目标机为源流配置 RK860 同一 mtenv、ffenv 和库路径。u 为项目 out/acceptance/rk862-delivery 的独立解包目录。VLC 录像经 RC 42876 的 stop、quit 刷新。严格解码、音频检测与时钟命令见 [WIN854](realtime-composition-win854-frozen-validation.md)。

```bash
mkdir out/acceptance/rk863 && cd out/acceptance/rk863
while [ "$(date +%s)" -lt 1796354829 ];do sleep 0.2;done
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61030?rtcpport=61031&pkt_size=1200' >s0.out 2>s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61040?rtcpport=61041&pkt_size=1200' >s1.out 2>s1.log & s1=$!
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT "$u/bin/rkmpp_composition" 192.168.130.229 192.168.96.122 42874 >cli.log 2>cli-error.log & cli=$!
echo PIDS=$s0,$s1,$cli; (while test -d /proc/$cli; do ps -p $cli -o pid=,pcpu=,rss=; sleep 2; done)>resources.log & mon=$!; echo MON=$mon; sleep 5; cp /proc/$cli/maps maps.txt; wait $s0;echo S0=$?;wait $s1;echo S1=$?;sleep 30
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61030?rtcpport=61031&pkt_size=1200' >re-s0.out 2>re-s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61040?rtcpport=61041&pkt_size=1200' >re-s1.out 2>re-s1.log & s1=$!
echo RE_PIDS=$s0,$s1;wait $s0;echo S0_2=$?;wait $s1;echo S1_2=$?;sleep 20; if [ "$(readlink /proc/$cli/exe)" = "$u/bin/rkmpp_composition" ];then kill -INT "$cli";fi;wait "$cli"; echo CLI_EXIT=$?
```

```powershell
$p=Start-Process 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 0 -f "udp and (dst portrange 42874-42875)" -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk863.pcapng -a duration:354 -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk863-capture.log' -PassThru; "CAP=$($p.Id)";$cap=$p
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk863-vlc.log --extraintf=rc --rc-host=127.0.0.1:42876 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk863-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk863-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk863-received.ts}}" --sout-keep rtp://@:42874' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
while([DateTimeOffset]::UtcNow.ToUnixTimeSeconds() -lt 1796354829) {Start-Sleep -Milliseconds 150}
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk863-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk863-source2.log' -PassThru; $s2=$p; "src2=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk863-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk863-source3.log' -PassThru; $s3=$p; "src3=$($p.Id)"
$s2.WaitForExit(); $s3.WaitForExit(); "exits=$($s2.ExitCode),$($s3.ExitCode)"
Start-Sleep -Seconds 30
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk863-re-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk863-re-source2.log' -PassThru; $s2=$p; "src2=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk863-re-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk863-re-source3.log' -PassThru; $s3=$p; "src3=$($p.Id)"
$s2.WaitForExit(); $s3.WaitForExit(); "exits=$($s2.ExitCode),$($s3.ExitCode)"
```

清理本轮和 RK862 的抓包、原生快照、录像、日志与独立解包验证目录；交付目录、归档及校验文件保留。

