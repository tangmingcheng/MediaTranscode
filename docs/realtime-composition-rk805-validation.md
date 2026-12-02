# RK805 公共 C 入口四源 RTP 至 H.264 3840×2160p30 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP

临时复制仓库 C 示例，仅替换 config.output.width 和 height 为 3840、2160。第一次链接时诊断 shell 缺少目标环境，链接器报告 MPP 符号未解析。启用 mtenv、ffenv 并使用与 RK804 实流完全相同的依赖目录后重链成功。程序 SHA-256 为 4bc69c31145495fecc56d558dee1b3d84d39688ea2d8533126d47017fe5b18ad。编码器读回 3840×2160；调用命令未传驻留时间上限。

~~~bash
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61030?rtcpport=61031&pkt_size=1200' >s0.out 2>s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61040?rtcpport=61041&pkt_size=1200' >s1.out 2>s1.log & s1=$!
./rkmpp_composition 192.168.130.229 192.168.96.122 42866 >cli.log 2>cli-error.log & cli=$!
~~~

~~~powershell
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk805-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk805-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk805-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk805-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
~~~

第二轮沿用相同命令，日志前缀改为 re-s0、re-s1、rk805-re-source2、rk805-re-source3。首轮目标机源 PID 2190928、2190929，Windows 源 25276、37448，C 调用进程 2190930，资源监控 2190931，接收端 VLC 14420、dumpcap 34672。
第二轮目标机源 PID 2202907、2202908，Windows 源 10348、14428。两轮八个 FFmpeg 均自然退出 0。第二次全失源后保留 25 秒观察，再核实 /proc/2190930/exe 路径并发 SIGINT。C 示例通过 request_stop 结束，退出 0。最终 state=4、completion=2、elapsed_ms=286221、encoded=94681、worker_errors=0、平均整机 CPU 18.294%，采样峰值 RSS 69656 KiB。发送累计提交 244799 个数据报，deadline_misses=0，积压最大驻留 62344159 ns。滤波相位日志取值为 13605、22675 ns。
