# rk612 四源 H.264/HEVC RTP 至 H.264 1280×720p30 VBR 8–12 Mbps 与 AAC 192 kbps MPEG-TS/RTP 的 C 接口复验

源码 e39935b9。在目标机用更新的 Release 静态库重链示例。采用 [rk610 示例参数及双机命令](realtime-composition-rk610-validation.md) 和 [rk609 源端与 VLC 命令](realtime-composition-rk609-validation.md)，运行号替换为 rk612。目标端 bash run.sh 调用 ./sample 192.168.130.229 192.168.96.122；首轮结束后 bash reentry.sh 与 Windows 两路同参数发送命令重入。VLC 接收 rtp://@:42024。

首轮目标运行器 2633929，源 2633931/2633932，示例 2633933，监控 2633935，Windows 源 33088/17832，VLC 24168。重入运行器 2645015，目标源 2645016/2645017，Windows 源 24920/9264。两轮共八个源自然退出 0；原示例持续运行，第二次全黑后主动 TERM 停止，退出 0，VLC 经 RC 42120 quit。

VLC 原生快照的四象限灰度标准差，第 301 帧为 16.26/16.25/22.10/18.59，第 3901 帧全幅亮度 [0,0]，第 4801 帧恢复至 17.62/17.63/20.17/14.92，第 8101 帧再次全黑。录制时长 282.75 秒。对录制执行以下命令，检测到 H.264 1280×720、AAC 44100 Hz 双声道，119.476621–147.258662 秒静音，随后恢复，264.930408 秒起再次静音直到结束。

```powershell
& D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -nostdin -i out/acceptance/composition-rk612-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL
& D:/mabs/local64/bin-video/ffprobe.exe -v error -show_entries stream=codec_name,width,height,sample_rate,channels -of compact out/acceptance/composition-rk612-received.ts
```

示例运行 286949 ms，encoded=94933，worker_errors=0，整机 CPU 指标 19.904%，轮询峰值 RSS 57076 KiB，两代各有 33 条 filtered_phase_ns=15873。C 接口本轮四源启动、失源和重入音画观察通过。独立 CLI 的上一次通过基于修复前构建；以新构建实测后再打包。rk610 首次持续输入期间的发送超期仍为可靠性风险。
