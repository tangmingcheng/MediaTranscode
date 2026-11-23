# r563 Windows 四源采样修复复验

提交 1995fcc0，Release realtime CLI SHA-256 B28C4DE0DD8A7010B68D988AC8D6098137170AFDBB82BF1A79FB8C300CF5552C。执行 [r562](realtime-composition-r562-validation.md) 命令，所有 r562 替换为 r563。VLC PID 19528、Nsight 34432、CLI 632、首轮四源 32600/19120/10576/25672。四源自然退出 0，CLI 在首轮媒体期间先因视频 AU 准入失败结束，跟踪器返回 1，未启动重入。VLC 经 42120 RC quit 关闭。

CLI 自身最终报告 cpuSamples=374、processThreads=178、平均单核当量 43.298%、整机 1.968%、峰值工作集 321605632 字节；退出后图内 payload 为零，压力失败计数 2。旧版 r562 在首次枚举线程时退出，本轮已跨过这一故障点。VLC 录制经 ffprobe 检出 H.264 1280×720 和 AAC，时长 100.014933 秒。第一代音频序号 4511 滤后相位 13606 ns。未验证失源和重入。

视频 AU 3009 成功 sendFrame 区间为 3800568869900–3800608454300 steady ns，耗时 39.584400 ms。复用就绪时比期限早 2.719734 ms；准入时剩余 2.652234 ms，需 5.192320 ms，缺口 2.540086 ms。首错 TS accepted-work admission check exceeds original deadline，stage=unpublished_AU_conservative_possible_report_allowance，publication=0。与 r560 相比，本帧到达时仍有发送窗口，但不足以完成保守估算的服务。

将 nsys-rep 通过 nsys export --type=sqlite 导出，检查 NVVIDEO_ENCODER_API 与 StringIds。总计 43 条编码器 API 事件及标记，唯一 EncodePicture 为采集开始后 5.223797611 秒，DestroyEncoder 在 5.233381494 秒返回。后续 CLI 实际绑定 h264_nvenc 并编码到 AU 3009，报告没有对应运行区间的 EncodePicture 或 LockBitstream。因而不能用这一报告划分失败帧的 NVENC 内部耗时。继续使用相同跟踪参数并不能保证捕获运行时编码器。

## 发送窗口与编码包大小

AU 3009 的同 token 日志记录 codec_packet_bytes=30568。按本轮 50000000 bit/s，准入剩余的 2652234 ns 最多容纳 16576 个完整字节。若该编码包仍须全部发送，即使协议开销为零也需 4890880 ns，比可用窗口多 2238646 ns。该条件计算使用编码器输出字节数，不将其冒充为准入时的剩余 TS 载荷。

源码核验发现 publication=0 在 MediaTsAcceptedWorkPlanner::validateTail 内固定传入，它标识当前检查的是未发布尾部，单凭此值无法证明该 AU 先前发布了零个前缀。真实 tail.payloadBytes 由 MediaTsPendingEmission::unpublishedTail 根据剩余 TS 包数计算。r563 已保存的错误没有剩余字节数或已发布前缀数。要最终区分上游晚到与保守 RTCP 预算导致的拒绝，需要在同一失败调用取到剩余 TS 字节数和媒体单独占用的发送时间；以整帧大小回算不能代替这一证据。
