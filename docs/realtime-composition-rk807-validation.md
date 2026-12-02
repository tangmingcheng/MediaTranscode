# RK807 解包C 示例 1280×720p30 四源 H.264/HEVC RTP 至 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP

解包位置为 /home/tang/MediaTranscode-composition-09093919/out/delivery/unpacked-rk807/media-transcode-rkmpp-58412733-20261202-portable。源为指定连续 120 秒媒体，第二轮复用源命令，日志增加 re- 前缀。

~~~bash
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61030?rtcpport=61031&pkt_size=1200' >s0.out 2>s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61040?rtcpport=61041&pkt_size=1200' >s1.out 2>s1.log & s1=$!
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT /home/tang/MediaTranscode-composition-09093919/out/delivery/unpacked-rk807/media-transcode-rkmpp-58412733-20261202-portable/bin/rkmpp_composition 192.168.130.229 192.168.96.122 42874 >cli.log 2>cli-error.log & cli=$!
~~~

~~~powershell
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk807-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk807-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk807-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk807-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
~~~
首轮目标机源 PID 2294319、2294323，Windows 源 34148、35960；第二轮目标机 2306754、2306755，Windows 1452、37756。SDK 2294324，监控 2294325，VLC 23388，dumpcap 16680。核对 /proc/2294324/exe 及 maps，FFmpeg、MPP、RGA 均实际来自新解包的 lib/。首轮四源自然结束，SDK 于 142967 ms 仍运行，encoded=42857、worker_errors=0。
两轮八源均自然退出 0。第二次全失源后核实解包进程路径并发 SIGINT，示例调用 request_stop，退出 0。最终 state=4、completion=2、elapsed_ms=285248、encoded=90528、worker_errors=0，平均占用整机 CPU 18.614%，采样峰值 RSS 106016 KiB。共提交 255174 个数据报，deadline_misses=0，积压最长驻留 61114227 ns，滤波相位 15873、22676 ns。
