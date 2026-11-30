# RK788 解压版四路 RTP → H.264 3840×2160p30 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP

目标机 192.168.130.229。SDK 在 /home/tang/MediaTranscode-composition-09093919/out/delivery/media-transcode-rkmpp-9e6b081e-20261130，独立归档同目录下以 -portable.tar.gz 结尾。归档 SHA-256 和实际解压目录的 package_portable.py --check 均通过。目标构建增量重链前逐文件对照 9e6b081e；生产源码仅两处错误文案不同，已同步。保留原文件于 out/rollback/rk787-source。

包内 C 示例 PID 1372156，RK 源 1372154、1372155，资源监控 1372157，Windows 源 32264、34672，VLC 32124。/proc/1372156/maps 证实 libavcodec.so.62、libavutil.so.60、librga.so.2、librockchip_mpp.so.1 均来自独立解压目录的 lib/。接收端已开始写入录像。

目标机实际执行的临时脚本如下。

~~~bash
source /opt/mt-tools/mtenv.sh
mtenv on
source /etc/profile.d/ffenv.sh
ffenv on
export PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin:$PATH
export LD_LIBRARY_PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/rk748-pool:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/mpp-lineage/build/mpp:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavutil:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavfilter:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavformat:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswresample:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswscale:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavcodec:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/lib:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-mpp-cancel-eos-20261118/lib:/opt/mt-tools/gcc-12.4-native/lib64
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk788 || exit 1
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61030?rtcpport=61031&pkt_size=1200' >s0.out 2>s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61040?rtcpport=61041&pkt_size=1200' >s1.out 2>s1.log & s1=$!
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT /home/tang/MediaTranscode-composition-09093919/out/delivery/unpacked-rk788/media-transcode-rkmpp-9e6b081e-20261130-portable/bin/rkmpp_composition 192.168.130.229 192.168.96.122 42856 >cli.log 2>cli-error.log & cli=$!
echo $s0 $s1 $cli >pids
(while kill -0 "$cli" 2>/dev/null; do ps -p "$cli" -o etimes=,pcpu=,rss=; sleep 1; done) >monitor.log & mon=$!; echo $mon >>pids
wait $s0; echo source0=$? >results; wait $s1; echo source1=$? >>results; wait $cli; echo cli=$? >>results; wait $mon
~~~

Windows 实际执行命令如下。

~~~powershell
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk788-vlc.log --extraintf=rc --rc-host=127.0.0.1:42858 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk788-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk788-received.ts}}" --sout-keep rtp://@:42856' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk788-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk788-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk788-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk788-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
~~~

第二轮重复上述四个发送命令，Windows 日志前缀 source 改为 re。目标源 PID 1382565、1382566，Windows 源 27828、31052。两轮全部八个 FFmpeg 自然退出 0。全失源时服务继续运行。第二轮结束并观察黑场后，按 /proc/exe 核实 PID，再向示例发送 TERM；示例退出 0，state=4、completion=2、worker_errors=0，运行 268133 ms，RSS 峰值 62280 KiB，末次整机 CPU 18.735%。生产日志无 rtp_reorder_gap；八个 A/V 时钟采样的 filtered_phase_ns 范围为 20409–22676。

VLC 接收 7950 帧；八组逐格原片对齐的相关系数中位数均为 0.9988。未检出持续至少 6 帧的异常冻结，VLC 有一次 49 ms 迟显。按 90 kHz 时间基排序，最大相邻视频 PTS 间隔 4245 tick（47.17 ms），音频为 3335 tick（37.06 ms）。全黑帧范围 [3600,3974)、[7667,7950)。VLC 原生 scene 快照沿用 RK787 文档回放命令，起点改为 20、126、170、259 秒。第一、第三张均有四格内容，第二、第四张整帧亮度范围为 0–0。按 RK787 同一 silencedetect 命令检查录音，仅有 119.840068–135.039796 和 254.036327–264.931519 秒两段静音。重入后恢复有声。

归档 SHA-256：11978cb059b06ee0b171ff43a2b76b4cabe6f11678e0a21d58c5f698a32e331c。本轮验收覆盖解压包的独立 C 程序；先前 RK785 覆盖构建目录的独立实时 CLI。RK786 的偶发 RTCP 时间回退仍未定位。
