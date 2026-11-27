# RK767 四源 H.264/HEVC RTP 至 H.264 3840×2160p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 的接收音轨验证

生产代码 33778ec2。真实 CLI、FFmpeg 和 VLC 命令沿用 [RK749](realtime-composition-rk749-validation.md)，运行标识 rk767，RTP 输出/接收端口 42772、RC 42774。VLC 同时播放并录制 TS，双端口均核实属于 PID 25372。按 [RK764](realtime-composition-rk764-validation.md) 同规格重入，首轮目标源 1470099/1470100、CLI 1470101、监控 1470103/1470105，本机源 29228/37300；第二轮目标源 1484037/1484038、本机源 20272/14368。八个源均自然退出 0。CLI 第二次全失源后继续输出，核实身份后 TERM 停止退出 0。

接收成片 516.700733 秒。ffprobe 确认 H.264 3840×2160、AAC 44100 Hz 双声道。VLC 第 601 帧各格标准差 22.1/22.1/23.7/22.1，第 3901、4501 帧全黑，第 5401 帧恢复至 15.6/15.6/22.3/17.3。首轮有声，114.098571–183.010907 秒静音，随后恢复有声，298.232336 秒后静音至结束。运行中另有七段超过 1 秒静音，起点为 4.105、36.102、46.157、56.161、68.120、80.125 和 244.060 秒。本机原始连续源以相同阈值分析未检出静音。录制开头有 DTS 回退告警。因此失源与恢复的音频行为已观察到，但持续有声验收未通过。

CLI 记录 34 次 rtp_reorder_gap cause=window_exceeded，按 SSRC 分布 20/13/1 次；一个样本 pending=65、window=64。目标机全局 UDP InErrors、RcvbufErrors 均未增长。源 2 漂移跟踪包含 9 个 generation，最大观测原始相位 22677 ns。尚未逐包证明每次缺号出现在网络、接收还是重排阶段。聚合器输出 real_samples=9253981、silence_samples=13544355，workerErrors=0、droppedBuffers=0，平均 CPU 单核口径 94.523496%，峰值工作集 67719168 字节，同尺寸 DMA 对象采样峰值 366。

```powershell
& D:/mabs/local64/bin-video/ffprobe.exe -v error -show_entries format=duration:stream=codec_name,width,height,sample_rate,channels -of compact D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk767-received.ts
& D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -i D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk767-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL
& D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL
```
