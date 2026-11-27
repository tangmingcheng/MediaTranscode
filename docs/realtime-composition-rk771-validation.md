# RK771 四源 RTP 至 H.264 3840×2160p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 的持帧定位

C 示例、目标库、四源 FFmpeg、VLC 命令同 [RK770](realtime-composition-rk770-validation.md)，标识 rk771，RTP 输出和 VLC 接收端口 42788，RC 42790，本轮未抓包。VLC PID 14876，目标源 1700405/1700406、C 示例 1700407、监控 1700409/1700411，本机源 2928/5436。四源自然退出 0。示例在 elapsed_ms=120006 自行退出 1，encoded=37948、worker_errors=2、rss_bytes=69271552、cpu_machine_percent=21.646。最大绝对原始漂移相位 13606 ns。首错 RGA canvas synchronous tile job，滤镜返回 Cannot allocate memory (native=-12)。未进入第二轮。

VLC 第 2101 帧四格灰度标准差 32.2/32.2/35.9/32.2，ffprobe 确认接收录制 112.726856 秒、3840×2160 H.264、44100 Hz 双声道 AAC。system-dma32 按 fdinfo 中 5136384 字节、exporter/inode 去重，峰值 624。四路首次真实贡献均在单调时钟 964968.061 秒前；964968.68 秒采到 429 个对象，964970.75 秒为 620 个。峰值形成过程跨过首次输出。

失败时聚合节点已提交 3396 帧，各路候选队列仅 2/112；AvBoundReleaseExtractor 至 HardwareTransfer 的边 21→24、40→43、64→67、88→91 的末次占用/历史峰值分别为 112/112、112/112、11/14、112/112。这些边合计持有 347 个队列项目，不能把全部 624 个 DMA 缓冲区归因于这些引用。下一步须核对启动批次原子发布与运行期逐帧背压共用的容量契约。
