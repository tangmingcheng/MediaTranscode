# RK861 新静态库 C 示例四源 RTP 至 720p30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP

2026-12-04，冻结源码 bc0a5dda53ffae4f7e7bad6724a837ca58988b7a。目标构建位于 /home/tang/MediaTranscode-composition-09093919/out/build/rk-release。按正式脚本同一合并顺序与工具链独立编链，全新合并库 SHA-256 为 57bd11c1a3615c4ab29ca9e07971ea5906e01eb4295ba8529798954d925ac4ad，C 示例为 d4c5f0a6197a85ce7639ea5e228e3c44ba8564a468cc2b992887728ba3e56c5e。两次全失源持续输出黑屏、静音，重入后四格与源 2 的 AAC 恢复。调用方停止退出 0，本轮通过。

| 观测 | 结果 |
|---|---|
| 进程 | 控制器 2680958，示例 2683956，资源监控 2683957。首轮 FFmpeg 2683954/2683955/18444/7500，第二轮 2694812/2694813/28008/30912，八次退出 0。dumpcap 30988，VLC 9352。 |
| 传输 | 捕获 248259 包，丢弃 0。248185 个 RTP、301186152 B；无序号中断，74 个 RTCP SR 全部匹配，TS 边界/同步字正确，最大 RTP 间隔 37.677 ms。 |
| 停止与资源 | state=4、completion=2、elapsed_ms=289365、encoded=95796、worker_errors=0、deadline_misses=0。末次快照 RSS 68599808 B，CPU 占整机 18.021%；每 2 秒采样峰值 67024 KiB。两代末滤后 A/V 相位 15873/2268 ns。 |
| VLC | 61 张原生快照。帧 601 四格灰度标准差 18.47/18.48/15.69/31.41，3601 全黑，4801 四格恢复，8401 再次全黑；一次迟显 46 ms。 |

线端、VLC 的视频与音频严格解码四次均退出 0；网卡/VLC 为 8570/8564 帧，VLC 重封装 rawvideo 写出有非单调 DTS 提示。全黑区间为单帧 3436，两份媒体均为 [3564,4277)，以及线端 [8029,8570)、VLC [8029,8564)。线端静音 113.197211–142.570522、261.554626–285.651882 秒；VLC 113.120612–142.493401、261.478050–285.412358 秒。网卡首末视频 PTS 0/285.633333、音频 0/285.628667 秒，最大间隔 33.334/23.223 ms；VLC 首末视频 0.4/285.756422、音频 0.4/285.789144 秒，最大间隔 52.045/41.933 ms。

第二轮四格首次恢复在 4416/4416/4277/4338 帧。按 WIN854 灰度与原片对齐判据，两份媒体各有 660 段 ≥200 ms 低运动区间，657 段可在原片内完整对齐，均未发现原片持续运动但输出冻结，3 段位于原片边缘。

## 实际命令

目标机使用 RK860 同一 mtenv、ffenv 和受验动态库路径，源码、构建、工具和每个库均经过核对。Windows 发送两路源、VLC 原生播放并录制；逐帧、音频与时间戳核验采用 [WIN854 的真实解码命令](realtime-composition-win854-frozen-validation.md)。

```bash
cd /home/tang/MediaTranscode-composition-09093919 && mkdir out/acceptance/rk861 && cd out/acceptance/rk861
build=../../build/rk-release; src=../../..; cache="$build/CMakeCache.txt"
cacheval(){ sed -n "s/^$1:[^=]*=//p" "$cache" | head -1; }
cc=$(cacheval CMAKE_C_COMPILER); cxx=$(cacheval CMAKE_CXX_COMPILER); ar=$(cacheval CMAKE_AR); ranlib=$(cacheval CMAKE_RANLIB); rga=$(cacheval MEDIA_RGA_LIBRARY)
for f in libmedia_transcode_beta.a libmedia_transcode_realtime_application.a libmedia_transcode_core.a; do test -s "$build/$f" && sha256sum "$build/$f"; done
printf 'CREATE merged.a\nADDLIB %s/libmedia_transcode_beta.a\nADDLIB %s/libmedia_transcode_realtime_application.a\nADDLIB %s/libmedia_transcode_core.a\nSAVE\nEND\n' "$build" "$build" "$build" | "$ar" -M && "$ranlib" merged.a && "$cc" -std=c11 -Wall -Wextra -Werror -I"$src/include" -c "$src/examples/rkmpp_composition.c" -o composition.o && "$cxx" composition.o merged.a $(pkg-config --libs libavfilter libavcodec libavformat libavutil libswscale libswresample) "$rga" -pthread -ldl -o rkmpp_composition && sha256sum merged.a rkmpp_composition && file rkmpp_composition && echo LINK_OK
mkdir out/acceptance/rk861/live && cd out/acceptance/rk861/live
while [ "$(date +%s)" -lt 1796353764 ];do sleep 0.2;done
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61030?rtcpport=61031&pkt_size=1200' >s0.out 2>s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61040?rtcpport=61041&pkt_size=1200' >s1.out 2>s1.log & s1=$!
"$PWD/../rkmpp_composition" 192.168.130.229 192.168.96.122 42874 >cli.log 2>cli-error.log & cli=$!
echo PIDS=$s0,$s1,$cli; (while test -d /proc/$cli; do ps -p $cli -o pid=,pcpu=,rss=; sleep 2; done)>resources.log & mon=$!; echo MON=$mon; wait $s0;echo S0=$?;wait $s1;echo S1=$?;sleep 30
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61030?rtcpport=61031&pkt_size=1200' >re-s0.out 2>re-s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61040?rtcpport=61041&pkt_size=1200' >re-s1.out 2>re-s1.log & s1=$!
echo RE_PIDS=$s0,$s1;wait $s0;echo S0_2=$?;wait $s1;echo S1_2=$?;sleep 20; if [ "$(readlink /proc/$cli/exe)" = "$(readlink -f ../rkmpp_composition)" ];then kill -INT "$cli";fi;wait "$cli"; echo CLI_EXIT=$?
```

```powershell
$p=Start-Process 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 0 -f "udp and (dst portrange 42874-42875)" -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk861.pcapng -a duration:323 -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk861-capture.log' -PassThru; "CAP=$($p.Id)";$cap=$p
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk861-vlc.log --extraintf=rc --rc-host=127.0.0.1:42876 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk861-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk861-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk861-received.ts}}" --sout-keep rtp://@:42874' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
while([DateTimeOffset]::UtcNow.ToUnixTimeSeconds() -lt 1796353764) {Start-Sleep -Milliseconds 150}
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk861-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk861-source2.log' -PassThru; $s2=$p; "src2=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk861-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk861-source3.log' -PassThru; $s3=$p; "src3=$($p.Id)"
$s2.WaitForExit(); $s3.WaitForExit(); "exits=$($s2.ExitCode),$($s3.ExitCode)"
Start-Sleep -Seconds 30
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk861-re-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk861-re-source2.log' -PassThru; $s2=$p; "src2=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk861-re-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk861-re-source3.log' -PassThru; $s3=$p; "src3=$($p.Id)"
$s2.WaitForExit(); $s3.WaitForExit(); "exits=$($s2.ExitCode),$($s3.ExitCode)"
```

源全部自然退出后再观察 20 秒，核实 PID/exe 后发送 SIGINT；VLC RC 42876 使用 stop、quit 刷新。验收后按本轮清单清除临时媒体和编链文件。

