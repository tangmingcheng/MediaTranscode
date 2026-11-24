# RK649 四源 H.264/HEVC 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP

沿用 [RK641](realtime-composition-rk641-validation.md) 四路 FFmpeg、realtime CLI、VLC 和监控命令，运行编号改为 rk649，目标机执行 bash run.sh >runner.log 2>&1。出口 50 Mbps，最大驻留 100 ms。runner 3743464、目标源 3743466/3743467、CLI 3743468、监控 3743470、Windows 源 10036/39296、VLC 5092。

CLI 自行退出 1，节点 96 在 unpublished_AU_conservative_possible_report_allowance 的准入检查中报告服务时间缺口 1.628870 ms。聚合节点 6 共构建 6 次，build_video 最大 14.656470 ms，canvas 最大 14.463967 ms。24 次源 epoch 查询最大 1.166 µs，6 次视频预留最大 11.375 µs。相邻调用间隔最大 61.948303 ms，各最大值可以来自不同帧。本轮未复现 RK648 的 169.93 ms 构帧耗时，无法归因该历史样本。CLI 整机平均 CPU 43.09%，峰值工作集 55,271,424 B，workerErrors=1。提前退出，未完成失源、重入或持续音画漂移验收。

## 截止时间复核

节点 96 的运行时钟（ns）：release=2979965027，available=3011373949，deadline=3013298359，duration=3553280。该未发布尾段从允许发送到截止共 33.333332 ms。准入计算给出的最早开始时间距 release 已有 31.408922 ms，仅余 1.924410 ms，低于预计所需 3.553280 ms。available 是服务投影，不能将这 31.408922 ms 全部记作线程迟醒。需要在同一次失败内对齐 observed_now_ns、projected_available_ns、media_service_ns 和 rtcp_allowance_ns。

源码中 MediaTsPendingEmission::unpublishedTail 取下一数据报的 notBefore 与原 AU 截止时间；MediaTsDatagramEmissionSchedule::beginAccessUnit 校验完整 AU 窗口与计划一致。该尾段的剩余窗口不能代表整条链路的最大驻留，也无法单独证明 100 ms 配置过严。
