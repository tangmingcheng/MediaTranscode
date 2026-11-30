# WIN781 四源 RTP 至 H.264 3840×2160p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 启动耗时

执行 [WIN780 的全部命令](realtime-composition-win780-validation.md)，保持二进制 788342e0、源文件和编码规格；运行文件标识为 win781，RTP 42828、RC 42830。VLC PID 30652 已绑定两个端口。四源 FFmpeg 30008/6648/30032/30776，CLI 26328。CLI 自行退出 1；核实身份后终止四源并通过 RC stop、quit 关闭 VLC。本轮启动失败，无重入、画面或持续漂移通过结论。

原始错误：MPEG-TS deadline expired before prefix publication publication_kind=maintenance prefix_release_ns=5430522000 publication_deadline_ns=5497188668 observed_ns=5792657700。检查晚于截止点 295.469 ms。产生 TS 数据报 0，已接纳媒体 AU 0。第一批 PCR 和 PSI 由 MediaTsMuxSession::start 初始化为同一个传输起点，此值等于本轮 sampled_master_ns。first_emit_ns 为 5470278653，first_dispatch_ns 为 9663299453。

准备观测中 transport_buffer 为 0.888 ms，ts_mux 为 345.293 ms，其中嵌套的 ts_packetizer 为 307.801 ms。packetizer 计划 16836970 个活跃系列，mux 队列 16817325 项。预算字段 planned_bytes=446385949627392 表示系列存储计划的上界，不能当作实际分配量。当前代码在绑定启动纪元之后，按 maximumLiveSeries 为连续计数预留账本和观测暂存区。该创建路径自身已超过首个维护窗 66.667 ms。下一步核对 MediaTsFinalGraphStoragePlanner 的活跃系列上界与实际同时占用的关系，再划分准备和时钟绑定的时序。

最终 workerErrors=1、droppedBuffers=0、encodedPacketsPushed=32，峰值工作集 433147904 字节，仅一次 CPU 样本（整机口径 9.04%）。
