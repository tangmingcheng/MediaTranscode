# RK681 自动驻留四源 4K 真实发送

目标机增量构建通过。执行 RK680 的 FFmpeg、realtime CLI 和 VLC 命令，标识换为 rk681。四源 RTP，选取源 2 音频，输出 H.264 3840×2160 30 fps、8–12 Mbps VBR、AAC 192 kbps、50 Mbps 出口，省略最大驻留参数。runner 2150676，目标源 2150679/2150680，CLI 2150681，监控 2150683，Windows 源 37124/36760，VLC 38984。

4e708eab 后原图预检通过并进入发送。第一代视频 AU 2 的编码负载 283746 B，mux ready 5941961837 ns，早于 release 5951583738 ns。该 AU 未发布前缀。其剩余 290084 个 TS 字节需 221 个媒体报文，媒体服务 47.827840 ms，RTCP 预留 0.015360 ms，合计 47.843200 ms。截止时间 5991340391 ns，原窗口 39.756653 ms，供给缺口 8.086547 ms。即使从 release 准时发送，本批工作仍无法在该窗口内完成。CLI 自行退出 1，原始错误为 TS accepted-work admission check exceeds original deadline。

VLC 接收文件 0 B，无可验收画面、声音和持续漂移。进程峰值工作集 51748864 B，第 5 秒 ps 采样 CPU 13.8%。自动规划使用的 burstWireBytes 与单个 AU 的实际发送需求须继续对照 prepared 原子工作量及其权威来源。

发送窗口的代码核验：MediaTsMuxSession 将同一对 emitOnMaster、dispatchOnMaster 交给待发送 AU 和发送调度器。MediaTsDatagramEmissionSchedule::beginAccessUnit 要求两者之差严格等于计划窗口，并取 emitOnMaster 与前序可用时刻的较晚值作为服务起点。MediaTsPendingEmission::unpublishedTail 沿用预览得到的 notBefore 和原截止时间，准入层再取该起点与已接纳任务完成时刻的较晚值。由此可确定，在当前契约内，提前就绪的 9.621901 ms 可用于准备，能提前用于线上发送的时间为 0。若上游允许更早释放，则前序工作最迟须在 5943497191 ns 完成（截止时间减服务时长），距 mux ready 仅 1.535354 ms。现有验收记录没有前序完成时刻，无法证明改变释放契约足以通过。
