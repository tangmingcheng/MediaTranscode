# rk616 RKMPP 独立 CLI 四源 H.264/HEVC RTP 至 H.264 1280×720p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 的日志开销对照

e39935b9 构建，沿用 [rk613 的双机 FFmpeg、独立 CLI、VLC 与监控命令](realtime-composition-rk613-validation.md)，运行标识改为 rk616。目标机执行 bash run.sh、bash reentry.sh，独立 CLI 在 --media-id 之前增加 --quiet-graph，未加载探针。出口容量 50 Mbps，期限 100 ms。仅用于对照，记录中缺少两代 filtered_phase_ns。

首轮目标 runner 2777716，目标源 2777724/2777725，CLI 2777726，监控 2777728，Windows 源 35368/37636，VLC 7276。重入 runner 2791327，目标源 2791328/2791329，Windows 源 9784/27624。八个源均自然退出 0；CLI 第二次全失源后仍输出，核对可执行路径后 TERM 正常停止，退出 0；VLC 经 RC 42120 quit。第 301、3901、4801、9001 帧依次观察到四格、全黑、四格、全黑。有画面时四象限亮度标准差依次为 16.19/16.19/21.61/16.12 和 14.41/14.40/25.19/47.09。

对接收录制执行 ffmpeg -hide_banner -nostdin -i out/acceptance/composition-rk616-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL。静音区间为 122.170771–152.402154 秒及 270.067868–322.718866 秒。workerErrors=0，整机平均 CPU 17.709103%，峰值工作集 59428864 字节。默认诊断模式既有通过也有失败记录，单次关闭图日志后通过不能确定日志是故障原因，不能据此替代原规格完整验收。

编码侧核对：MediaEncoderEmissionPreflightAdapter 独立计算码控突发量与包容量；RKMPP 容量取码控突发量和对齐表面缓冲大小中的较大者。MediaPreparedEmissionResolver 将两项传给实时规划。超帧重试阈值不能作为已证实的硬上限，依据见 [rk549 编码线程路径与超限包实测](realtime-composition-rk549-validation.md)。
