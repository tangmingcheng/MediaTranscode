# RK856 最终静态库的 C 示例四源 H.264/HEVC RTP 至 720p30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP

2026-12-04，目标机源码根 /home/tang/MediaTranscode-composition-09093919，构建目录 out/build/rk-release，冻结 3aae26f6。直接从该目录的三个静态库按正式打包脚本相同 MRI 顺序生成可链接库，使用项目 CMake 缓存中的编译工具，以 C11、-Wall -Wextra -Werror 编译仓库的 examples/rkmpp_composition.c，再用 C++ 编译器链接最终合并库。ELF 为 AArch64，ldd 无缺少项，nm 验证 mt_beta_realtime_start_composition 已定义。该实例独立于 r4 的示例二进制。

| 构建输入或产物 | SHA-256 |
|---|---|
| libmedia_transcode_beta.a（外观层） | b98870fefc97561f2c3e6bd178f1ac914ee830422645b80a5304e6f5ab3b565e |
| libmedia_transcode_realtime_application.a | 43345b4bdc3a27bc69dc772ad52631f4efd01b88234224e7f8d14e1726e9dfed |
| libmedia_transcode_core.a | cf8ca3e4d890d148ea14c34cf2df16a9b8ce4679760d1cbcc8be3836360024a8 |
| 合并静态库 merged.a | 12aed2fdfb9e8978041764f201781e6133dd421668af1c9e1b1a656a38deb4af |
| 本轮链接的 rkmpp_composition | 06c23d4195fe8f5acc94796823af8265af7011a1fe97e7a904a95b7b8c19a615 |

## 两轮实流

初次编排误保留了 CLI 的 `<control`，shell 打开不存在的 FIFO 即退出，未运行 C 示例。精确清理该次 Windows 编排器 31884、源 35552/10208、抓包 29564、VLC 15888，并终止目标机源 2461796/2461797。该次不能作为验收。修正为调用新链接的示例，将实际运行前缀改为 rk856b，重新从完整原片执行。

RK856b 通过。两轮均为四路独立的 120 秒输入，三个 H.264、一个 HEVC，源索引 2 提供 44.1 kHz 双声道 AAC，固定 2×2 布局。两代在同一个示例进程中运行。第一次全失源后 elapsed_ms=130938，state=2、completion=0、encoded=42641、worker_errors=0，保持黑屏和静音。四源重入后四格与所选音频恢复；最后全失源仍持续输出。按 /proc 验证实例文件后发送 SIGINT，状态终值 state=4、completion=2、backend=6、elapsed_ms=289294、encoded=95695、worker_errors=0，示例退出 0。最终快照 rss_bytes=69447680、cpu_machine_percent=18.511；发送器 deadline_misses=0、pressure_failures=0。

| 项目 | 结果 |
|---|---|
| PID | C 示例 2471549，监控 2471550。第一轮 FFmpeg 2471547/2471548/35800/34620，第二轮 2482048/2482049/6608/12792，八次均退出 0。Windows 抓包 10304、VLC 35348。 |
| 网卡 | 捕获 247226 包，丢弃 0。247152 个 RTP、299902864 B 负载，序号中断 0，74 个 RTCP SR 计数吻合。TS 同步字均有效，最大相邻 RTP 间隔 34.2376 ms。 |
| VLC 观察 | 共 59 张原生快照，帧 601 四格灰度标准差 19.05/19.05/14.14/14.08，3901 全黑，5701 恢复至 35.97/35.96/24.79/18.90，8701 再次全黑；一次迟显 44 ms。 |

| 逐帧/声音检查 | 网卡 TS | VLC 录像 |
|---|---|---|
| 严格 H.264、AAC 解码 | 均退出 0，8561 视频帧 | 均退出 0，8553 视频帧；rawvideo 输出提示 DTS 非单调 |
| 全屏黑场帧序号（不含右端） | [3576,4323)、[8020,8561) | [3576,4323)、[8020,8553) |
| −60 dB 持续至少一秒的静音（秒） | 115.512834–144.102789、263.083152–285.350023 | 115.437574–144.027188、263.007914–285.042200 |
| 视频/音频最大相邻 PTS 间隔 | 33.334/23.223 ms | 42.988/32.878 ms |

以 128×72 面积缩放比较四格 64×36 灰度，沿用 RK833 的 0.25/255、连续六个差值（200 ms）低运动判据。两份媒体各有 233 段低运动，其中 229 段可与原片完整对齐，均由原片低运动解释。4 段跨越原片边界。第二轮四格于 4407/4407/4323/4384 帧恢复，校准的原片偏移为 +30/+30/+30/+60。首轮源 2、3 的三个对齐点中各有一个相差 248 帧，重复画面导致局部匹配有歧义，采用多点中位数。

## 实际命令

目标机在 RK853 的 mtenv、ffenv 和 LD_LIBRARY_PATH 环境内，执行下列编链命令。第一代启动前已逐项校验源、库、编译器和可执行文件。

```bash
cd /home/tang/MediaTranscode-composition-09093919 && mkdir out/acceptance/rk856 && cd out/acceptance/rk856
build=../../build/rk-release; src=../../..; cache="$build/CMakeCache.txt"
cacheval(){ sed -n "s/^$1:[^=]*=//p" "$cache" | head -1; }
cc=$(cacheval CMAKE_C_COMPILER); cxx=$(cacheval CMAKE_CXX_COMPILER); ar=$(cacheval CMAKE_AR); ranlib=$(cacheval CMAKE_RANLIB); rga=$(cacheval MEDIA_RGA_LIBRARY)
for f in libmedia_transcode_beta.a libmedia_transcode_realtime_application.a libmedia_transcode_core.a; do test -s "$build/$f" && sha256sum "$build/$f"; done
printf 'CREATE merged.a\nADDLIB %s/libmedia_transcode_beta.a\nADDLIB %s/libmedia_transcode_realtime_application.a\nADDLIB %s/libmedia_transcode_core.a\nSAVE\nEND\n' "$build" "$build" "$build" | "$ar" -M && "$ranlib" merged.a && "$cc" -std=c11 -Wall -Wextra -Werror -I"$src/include" -c "$src/examples/rkmpp_composition.c" -o composition.o && "$cxx" composition.o merged.a $(pkg-config --libs libavfilter libavcodec libavformat libavutil libswscale libswresample) "$rga" -pthread -ldl -o rkmpp_composition && sha256sum merged.a rkmpp_composition && file rkmpp_composition && echo LINK_OK

```

成功实流命令从项目的 out/acceptance/rk856 目录开始。Windows 单次接收持续覆盖两代，在两机约定的启动时间并行发送，两个 120 秒轮次之间等待 30 秒：

```bash
mkdir -p retry && cd retry
sleep 28
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61030?rtcpport=61031&pkt_size=1200' >s0.out 2>s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61040?rtcpport=61041&pkt_size=1200' >s1.out 2>s1.log & s1=$!
"$PWD/../rkmpp_composition" 192.168.130.229 192.168.96.122 42874 >cli.log 2>cli-error.log & cli=$!
echo PIDS=$s0,$s1,$cli; (while test -d /proc/$cli; do ps -p $cli -o pid=,pcpu=,rss=; sleep 2; done)>resources.log & mon=$!; echo MON=$mon; wait $s0;echo S0=$?;wait $s1;echo S1=$?;sleep 30
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61030?rtcpport=61031&pkt_size=1200' >re-s0.out 2>re-s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61040?rtcpport=61041&pkt_size=1200' >re-s1.out 2>re-s1.log & s1=$!
echo RE_PIDS=$s0,$s1;wait $s0;echo S0_2=$?;wait $s1;echo S1_2=$?;sleep 20; if [ "$(readlink /proc/$cli/exe)" = "$(readlink -f ../rkmpp_composition)" ];then kill -INT "$cli";fi;wait "$cli"; echo CLI_EXIT=$?

```

```powershell
$p=Start-Process 'D:/Wireshark/dumpcap.exe' -ArgumentList '-i "\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}" -s 0 -f "udp and (dst portrange 42874-42875)" -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk856b.pcapng -a duration:365 -q' -WindowStyle Hidden -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk856b-capture.log' -PassThru; "CAP=$($p.Id)";$cap=$p
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk856b-vlc.log --extraintf=rc --rc-host=127.0.0.1:42876 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk856b-native- --snapshot-format=png --video-filter=scene --scene-format=png --scene-ratio=150 --scene-width=480 --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk856b-live- --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk856b-received.ts}}" --sout-keep rtp://@:42874' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk856b-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk856b-source2.log' -PassThru; $s2=$p; "src2=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk856b-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk856b-source3.log' -PassThru; $s3=$p; "src3=$($p.Id)"
$s2.WaitForExit(); $s3.WaitForExit(); "exits=$($s2.ExitCode),$($s3.ExitCode)"
Start-Sleep -Seconds 30
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk856b-re-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk856b-re-source2.log' -PassThru; $s2=$p; "src2=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk856b-re-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk856b-re-source3.log' -PassThru; $s3=$p; "src3=$($p.Id)"
$s2.WaitForExit(); $s3.WaitForExit(); "exits=$($s2.ExitCode),$($s3.ExitCode)"
```

```text
D:/mabs/local64/bin-video/ffmpeg.exe -v error -xerror -err_detect explode -threads 6 -i FILE -map 0:v:0 -filter_threads 2 -vf scale=128:72:flags=area,format=gray -fps_mode passthrough -f rawvideo -
D:/mabs/local64/bin-video/ffmpeg.exe -nostdin -v info -xerror -err_detect explode -i FILE -map 0:a:0 -af silencedetect=noise=-60dB:d=1 -f null -
D:/mabs/local64/bin-video/ffprobe.exe -v quiet -show_streams -show_packets -show_entries stream=index,codec_type:packet=stream_index,pts_time -of json FILE
```

清理首次失败及 RK856b 全部 80 个本机临时文件，复查残留 0 个。目标机清理 RK855、RK856 及 retry 的测试文件和目录，包括临时示例与合并库；原三个构建库、正式 CLI、回退包、原片及 r4 均保留。
