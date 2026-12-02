# RK804 公共 C 示例四源 RTP 至 H.264 1280×720p30 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP

使用当前 RKMPP 生产构建重新链接仓库示例。程序 SHA-256 为 87b15fff048ab1f0be0469d4222441966bfb9ea59c91fbb7c095ef84680ae995。两轮均用指定 120 秒源；第二轮日志改为 re-s0、re-s1 和 rk804-re-source2、rk804-re-source3。调用方省略可选发送驻留上限。

~~~bash
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61030?rtcpport=61031&pkt_size=1200' >s0.out 2>s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61040?rtcpport=61041&pkt_size=1200' >s1.out 2>s1.log & s1=$!
./rkmpp_composition 192.168.130.229 192.168.96.122 42862 >cli.log 2>cli-error.log & cli=$!
~~~

~~~powershell
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk804-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk804-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk804-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk804-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
~~~

首轮目标机源 PID 2161891、2161892，Windows 源 25868、13172，SDK 2161893，资源监控 2161894。第二轮目标机源 2172348、2172350，Windows 源 17596、37000。首轮四个源自然退出 0。运行至 168.937 秒时已编码 54806 包，worker_errors=0，RSS 84471808 B，平均整机 CPU 19.484%。
第二轮四个源也自然退出 0。第二次失源后持续输出，按进程身份核实并发 SIGINT，由示例调用 request_stop。最终 state=4、completion=2、退出 0，运行 283252 ms、encoded=93107、worker_errors=0、平均整机 CPU 18.722%，进程采样峰值 82524 KiB。发送端提交 244885 个数据报，deadline_misses=0，最大积压驻留 63737938 ns。第二代末次音视频滤波相位为 15873 ns。
