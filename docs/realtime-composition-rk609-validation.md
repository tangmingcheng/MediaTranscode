# rk609 四源 H.264/HEVC RTP 转 H.264 1280×720p30 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP 双轮音画

采用 [rk593](realtime-composition-rk593-validation.md) 的全部 FFmpeg、独立 realtime CLI、VLC 和监控命令，运行号改为 rk609，仅将输出 RTP 端口 62024 改为 42024，VLC 接收 rtp://@:42024。当前 Windows netsh int ipv4 show excludedportrange protocol=udp 显示 61937–62036 被排除，使用 UdpClient 绑定 192.168.96.122 的 62024、62025 均报 10013；42024、42025 均可绑定。运行时确认 UDP 42024 归 VLC PID 18272。目标机使用原 ffmpeg-retry 库、50 Mbps 出口容量、100 ms 期限，无 uprobe 或亲和力调整。

目标执行 bash run.sh，runner 2508788、目标源 2508790/2508791、CLI 2508792、监控 2508794、Windows 源 13268/13140。首次四源自然退出 0。原生 VLC 快照第 601 帧四格灰度标准差 16.84、16.83、22.04、16.57；第 3601 帧全幅亮度 [0,0]。原 CLI 上执行 bash reentry.sh 并重新启动相同的 Windows 源命令，仅将 source 输出文件名改为 reentry；runner 2529282、目标源 2529283/2529284、Windows 源 27692/13624。第 5101 帧四格标准差 17.36、17.35、21.21、18.55；第 8401 帧再次全黑。第二轮四源均自然退出 0。CLI 在第二次全失源后继续输出，观测结束主动发送 TERM，退出 0；VLC 经 RC 42120 quit。

对接收录制执行以下离线命令：

```powershell
& D:/mabs/local64/bin-video/ffprobe.exe -v error -show_entries stream=codec_name,width,height,sample_rate,channels,r_frame_rate -of compact out/acceptance/composition-rk609-received.ts
& D:/mabs/local64/bin-video/ffprobe.exe -v error -select_streams v:0 -show_packets -show_entries packet=pts -of json out/acceptance/composition-rk609-received.ts
& D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -i out/acceptance/composition-rk609-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL
```

录制 297.32 s，H.264 1280×720、AAC 44100 Hz 双声道。ffprobe 报 r_frame_rate=60/1；8920 个视频包均有 PTS，90 kHz 首末为 41012 和 26790501，按展示时间实测 30.0084 包/秒，最常见步长 3000（7427 次）。选定源 2 的音频在 113.675488–156.442653 s 静音，随后恢复，274.118753 s 起再度静音至 297.317710 s。两代各 34 条匹配的 filtered_phase_ns 记录分别为 13606 和 18141。平均整机口径 CPU 17.841465%，峰值工作集 55422976 字节，workerErrors=0，droppedBuffers=0，encodedPacketsPushed=101772，退出时图载荷字节与对象均为零；graphPayloadPressureFailures=1。本轮通过四源双轮音画观察，既往间歇性发送期限失败仍未证明修复。
