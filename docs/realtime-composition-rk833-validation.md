# RK833 最终 r4 解包 C 示例双轮四源实流

沿用 RK832 独立解包且校验的 r4 文件。输入源与选定音频沿用 RK807，C 示例输出 1280×720p30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP。第二轮保留同一进程重入，源日志加 re- 前缀。

~~~text
D:/Wireshark/dumpcap.exe -i '\Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086}' -s 0 -f "udp and dst host 192.168.96.122 and dst port 42874" -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk833-recv.pcapng -a duration:900
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk833-vlc.log --extraintf=rc --rc-host=127.0.0.1:42876 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk833-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk833-received.ts}}" --sout-keep rtp://@:42874' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61030?rtcpport=61031&pkt_size=1200' >s0.out 2>s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61040?rtcpport=61041&pkt_size=1200' >s1.out 2>s1.log & s1=$!
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT "$PWD/../rk832/$bundle/bin/rkmpp_composition" 192.168.130.229 192.168.96.122 42874 >cli.log 2>cli-error.log & cli=$!
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk833-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk833-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk833-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk833-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
~~~

## 输入和运行记录

首轮 FFmpeg 源 PID 为 3658635、3658636、15008、34300；均自然退出 0。C 示例 PID 3658637，VLC PID 34484。第一次全失源后示例在 128992 ms 仍报告 state=2、completion=0、encoded=42245、worker_errors=0。第二轮源 PID 为 3669492、3669541、34096、20632。示例仍在原进程运行，接收源的时钟代数更新为 2，/proc/3658637/maps 确认 21 个运行库均来自 RK832 的独立 r4 解包目录。

## 双轮结论

第二轮四源均自然退出 0，末次全失源后持续输出。核对 C 示例进程路径后发送 SIGINT，示例调用 request_stop 自行退出 0，最终 state=4、completion=2、elapsed_ms=308489、encoded=102377、worker_errors=0、deadline_misses=0。SDK 记录整机 CPU 17.671%，采样峰值 RSS 62435328 B，滤后 A/V 相位采样 15873/22675 ns。后台按 /proc/3658637/stat 每 2 秒采样的进程 PID 为 3660899，正常退出 0；276 秒窗口消耗 35703 个 100 Hz CPU tick。

网卡收到 248763 包，捕获丢弃 0。PT33、SSRC 684624910，跨 16 位序号回绕连续，TS 同步字有效；提取线端 TS 299743628 B，VLC 录像 298627660 B。两份均使用 FFmpeg -xerror -err_detect explode 严格解码 H.264 和 AAC，退出 0。VLC 录像开头写入 null 封装时提示 DTS 非单调；实时 VLC 仅一次 45 ms 迟显。

|媒体|视频包|AAC 包|视频排序 PTS 间隔 最小/中位/最大|AAC 排序 PTS 间隔 最小/中位/最大|
|---|---:|---:|---|---|
|接收网卡|9159|13147|3000/3000/3000|2089/2090/2090|
|VLC 录像|9150|13136|868/3000/3999|599/2090/3089|

PTS 单位 1/90000 秒。线端静音区段 119.841247–148.584490、267.563946–305.272744 秒，录像静音区段 119.764308–148.507392、267.487642–304.940181 秒，第一段之后所选 AAC 恢复。20/130/185/285 秒处的 VLC 原生快照在活动段四格均有内容，两次失源均全黑。活动快照逐格亮度标准差分别为 [13.82,13.84,13.83,13.71] 和 [14.22,13.57,14.03,14.10]。

两份视频分别逐帧缩至 128×72，各格与原片 64×36 对比。四格首轮来自原片的对齐偏移分别为 +4/+4/+4/+1 帧，第二轮起始可见帧 4427/4476/4457/4473，对齐原片偏移 +30/+30/+30/+60。整屏全黑区间 [3621,4427)、[8071,结尾)。每份媒体均有 218 个可完全对齐的低运动区段（逐帧平均差 ≤0.25/255，至少连续 6 帧间隔），原片最大相应平均差 0.220/255；未发现有效源上至少 200 ms 的额外冻结。另有 3 个跨原片末尾的区段不参与判定。

FFmpeg 严格解码、silencedetect、VLC scene 和 tshark 命令同 [RK832](realtime-composition-rk832-validation.md)，前缀改为 rk833，快照 S/E 为 20/23、130/133、185/188、285/288。PTS 使用 ffprobe -v error -threads 4 -show_entries stream=index,codec_name,width,height,sample_rate,channels,time_base:packet=stream_index,pts -of json FILE 对网卡与录像独立统计。额外监视进程和 VLC 在完成观测后退出。

清理完成。项目内 RK831、RK832、RK833 专属临时目录及本机三轮抓包、媒体、截图、日志均已核实无残留；保留指定 120 秒原片及正式 r4 SDK 和归档。
