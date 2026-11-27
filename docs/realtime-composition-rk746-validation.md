# RK746 四源全失联填充与同时重入

原 Release、FFmpeg/VLC/run.sh 均沿用 RK738 并将标识替换为 rk746。目标机 CLI 482679，监控 482681/482682，源 482677/482678，Windows 源 36704/32580、VLC 16772。约 10:52:04 停止四个精确源 PID，VLC 已录制 28438008 B；CLI 保持运行。四路按原参数和同一 120 秒源重新启动，目标机 PID 488146/488147、Windows PID 20784/35128。重入命令如下。

VLC 原生快照 00001、00301、00601 含非黑像素；00901–03001 的八张快照逐像素检查 RGB 三通道最小最大均为 0。快照可重复显示最后一帧，因此另对 35993728 B 的 VLC 录制逐帧解码。blackdetect 报 29.358044–65.4911 秒连续全黑 36.133056 秒；silencedetect 报 26.856871–65.544014 秒静音 38.687143 秒。两者终点接近录制结束，为该观测窗口的右边界，不表示已恢复。全源失联期间至少 36 秒黑屏静音输出有内容证据。10 个 filtered_phase_ns 样本均为 9070。平均 CPU 单核口径 90.64%，峰值工作集 62476288 B，droppedBuffers=0。

整体 FAIL。重入后观测到两个 video_only 时钟组 generation=2 locked=1；未取得四源全部恢复内容。CLI 自行退出 1，TS accepted-work admission check exceeds original deadline，stage=unmaterialized_PES，视频序号 1974、random_access=0、编码 1792973 B、至少 1832060 TS 字节与 1393 个媒体报文，最小媒体服务 302.044800 ms，窗口 146.684792 ms，仅媒体服务已超出 155.360008 ms。该包客观上无法按现有带宽和窗口完成，发送线程提早唤醒亦不能满足。编码器日志 Super-frame readback rc=0 mode=2 I=800000 P=800000 retries=1 split=0 out=0 drop=0；readback 与已输出包不能等同于单帧硬上限保证。

离线分析使用 FFmpeg -vf scale=320:180,blackdetect=d=1:pix_th=0.02 -af silencedetect=noise=-55dB:d=1，输出 null；原生 PNG 用 Pillow 逐图 getextrema。

```bash
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >re0.out 2>re0.log &
echo RE0=$! >>re.pids
/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin/ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >re1.out 2>re1.log &
echo RE1=$! >>re.pids
```

```powershell
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -vf "drawtext=fontfile=''C\:/Windows/Fonts/consola.ttf'':text=''frame=%{frame_num} pts=%{pts}'':fontsize=48:fontcolor=white:box=1:boxcolor=black:x=16:y=16" -c:v h264_nvenc -rc cbr -b:v 8200k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk746-re2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk746-re2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk746-re3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk746-re3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
```
