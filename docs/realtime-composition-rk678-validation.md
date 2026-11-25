# RK678 四源 4K 首帧发送复验

目标机 d39b9eab 增量构建通过，运行标识 rk678。CLI、FFmpeg 和 VLC 按 RK677 同规格执行，命令基线见 [RK593](realtime-composition-rk593-validation.md)。本轮把基线输出改为 3840×2160、42024，源和输出使用 rk678 标识，监控循环仅保留 date、ps 和 sleep。四源 H.264/H.264/H.264+AAC/HEVC，指定源 2 音频，H.264 VBR 8–12 Mbps、30 fps、AAC 192 kbps，出口 50 Mbps、显式 100 ms。未调整线程调度策略。

runner 2049761，RKMPP 源 2049769/2049770，CLI 2049771，监控 2049773；Windows 源 36228/8140，VLC 30184。

图预检通过，首双头网络激活后进入真实发送。首视频 AU 406407 B。emit 9357712376 ns，mux ready 9358237391 ns，dispatch 9457712376 ns。ready 比 emit 晚 0.525015 ms。四个前缀已发布，三个已完成；最后一个批次 264–324。序号 322 已提交。323 的 not_before 为 9457684782 ns，not_after 为 9457495416 ns，缺口 189366 ns。CLI 自行退出 1，原始错误为 Datagram GBRA reservation misses its immutable completion deadline。活动批次最大提交调用间隔 99460 ns，单次等待调用最长 4018661 ns。未使用内核跟踪，不能将全部等待归于调度器。

CLI 末次报告进程 CPU（整机口径）均值 27.303267%、峰值 42.021277%，10 个采样；工作集峰值 73908224 B。VLC 接收文件 0 B，未取得可核验的画面、声音和漂移。此轮证明新拓扑可激活且按原截止失败，尚未通过首帧、持续运行或重入门禁。
