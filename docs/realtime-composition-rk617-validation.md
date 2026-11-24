# rk617 四源 H.264/HEVC RTP 至 H.264 1280×720p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 的独立 CLI 验证

目标 192.168.130.229，生产源码 e39935b9043fdb884a9d5d3151fd3185f06952c3，CLI SHA-256 f7b4ea469bdd995dee74588edee135abd0fcdb001a163873e3fd6616914cdafa。采用默认图诊断，无探针。使用 [rk609 的两端 FFmpeg、CLI、VLC 和监控命令](realtime-composition-rk609-validation.md)，运行号替换为 rk617。目标执行 bash run.sh，首次全失源后执行 bash reentry.sh 并在 Windows 重新运行两路 FFmpeg。

首轮 runner 2817447、目标源 2817449/2817450、CLI 2817451、监控 2817453，Windows 源 10756/30312、VLC 35116。重入 runner 2828545、目标源 2828546/2828547、Windows 源 33592/35664。八个源均自然退出 0；CLI 第二次全失源后继续输出，经核实 PID 主动 TERM 后退出 0。VLC 经 RC 42120 quit。VLC 第 601/3901/4801/8101 帧依次确认四格、全黑、四格、全黑。两次有画面时四格灰度标准差为 19.31/19.30/24.43/34.00 和 17.65/17.60/20.80/14.54。

接收录制 287.51 秒，ffprobe 确认 H.264 1280×720、AAC 44100 Hz 双声道。按 rk609 的 ffmpeg silencedetect 命令，静音区间为 119.407732–145.892222 秒及 263.542902–287.509615 秒。两代分别有 33/32 条滤后相位记录，分别为 13606/15873 ns。workerErrors=0，droppedBuffers=0，平均整机 CPU 19.242289%，峰值工作集 61489152 字节。与同版 [rk612 C 示例](realtime-composition-rk612-validation.md) 一起满足构建产物的双入口四源音画功能验证。历史间歇性超期仍为交付风险；新解包产物尚须实流验证。
