# RKMPP 四源前置缩放预检 rk596

复用 [rk593 的完整命令与脚本](realtime-composition-rk593-validation.md)，将标识 rk593 替换为 rk596。使用提交 13d410eb 对应的前置缩放修改增量构建 realtime CLI。目标 runner 210432，FFmpeg 210434/210435，CLI 210436，监控 210438；Windows FFmpeg 1368/35432，VLC 35884。

CLI 自然退出 1，原始首错为 `[CLI] realtime video graph preflight failed: InvalidArgument: Decoded release requires its atomic source frame ingress`。预检仍要求启动释放边的目标为 HardwareTransfer；新声明将释放边连接至 VideoPreparation。实际媒体处理未启动，无输出画面、音频或 A/V 漂移。末次 ps 采样 elapsed 4 s，进程 CPU 43.5%（单核口径），RSS 49968 KiB。中止后按 PID 清理两端源及 VLC，未执行重入。
