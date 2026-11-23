# rk586 RKMPP 四源启动失败

提交 7d5b49d7 对应的目标 Release realtime CLI SHA-256 为 47a6068144b94fe45236523b1137cfb8cbaae58c0cc60aa4f0aa78022f425d07。沿用 [rk584 的实际命令](realtime-composition-rk584-validation.md)，标识替换为 rk586；本轮并发启动首轮源、目标机 run.sh 和 VLC。目标源 PID 4130603、4130604，Windows 源 4416、324，VLC 22624，CLI 4130605，监控 4130607。

首次启动期间两处 scale_rkrga 报 RGA blit failed: -24，librga 输出 Too many open files。内核在 608021.144962、608021.146533 秒分别记录 Failed to alloc release fence fd。CLI 传播 av_buffersink_get_frame(video) 的 FFmpegFailure，native=-542398533，自然退出 1。最终 workerErrors=2，峰值工作集 94035968 字节，仅两次 CPU 样本，进程平均占整机 54.217568%，不能代表稳态。VLC 接收文件为 0 字节，无画面、音频漂移及重入证据。失败发生在安装用户态探针之前。

同启动环境的 Max open files 软限 1024、硬限 1048576。每秒按时间戳分组的 /proc/PID/fd 采样最大仅 255 项，未覆盖错误瞬间，不能由此证明泄漏或推导所需上限。启动失败后清理源，目标源退出 255，VLC 经 RC quit 退出。该故障与 rk584 已进入重入后发生的发送期限错误应分别复验。
