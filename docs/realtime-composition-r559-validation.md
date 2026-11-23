# Windows 四源实时对照 r559

执行 [r553 的六条 Windows 命令](realtime-composition-r553-validation.md)，运行标识替换为 r559。VLC PID 17340、CLI 25428、四路源 25420/15140/11924/30868。Release CLI 与 r554 的 SHA-256 相同。首个源进程的日志创建于 09:25:45.659，CLI 于 09:26:04.346 报 raw RTP video signaling probe reached open timeout before complete parameter sets，matching_rtp_packets=0、matching_datagram_bytes=0、parameter_sets=none。首源 FFmpeg 日志显示向 RTP 输出推进。CLI 在预检退出，未产生可与 RKMPP 比较的发送批次、A/V 漂移或可播放输出。四个源按本轮 PID 终止，VLC 通过 RC quit 关闭。本次 CLI 与源均在受限执行环境启动，收发路径尚未证实。
