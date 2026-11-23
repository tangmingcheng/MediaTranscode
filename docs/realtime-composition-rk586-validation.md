# rk586 RKMPP 四源启动失败

提交 7d5b49d7 对应的目标 Release realtime CLI SHA-256 为 47a6068144b94fe45236523b1137cfb8cbaae58c0cc60aa4f0aa78022f425d07。沿用 [rk584 的实际命令](realtime-composition-rk584-validation.md)，标识替换为 rk586；本轮并发启动首轮源、目标机 run.sh 和 VLC。目标源 PID 4130603、4130604，Windows 源 4416、324，VLC 22624，CLI 4130605，监控 4130607。

首次启动期间两处 scale_rkrga 报 RGA blit failed: -24，librga 输出 Too many open files。内核在 608021.144962、608021.146533 秒分别记录 Failed to alloc release fence fd。CLI 传播 av_buffersink_get_frame(video) 的 FFmpegFailure，native=-542398533，自然退出 1。最终 workerErrors=2，峰值工作集 94035968 字节，仅两次 CPU 样本，进程平均占整机 54.217568%，不能代表稳态。VLC 接收文件为 0 字节，无画面、音频漂移及重入证据。失败发生在安装用户态探针之前。

同启动环境的 Max open files 软限 1024、硬限 1048576。每秒按时间戳分组的 /proc/PID/fd 采样最大仅 255 项，未覆盖错误瞬间，不能由此证明泄漏或推导所需上限。启动失败后清理源，目标源退出 255，VLC 经 RC quit 退出。该故障与 rk584 已进入重入后发生的发送期限错误应分别复验。

rk587 单缓冲对照。rk523 在失败前看到 1023 个描述符（979 个 DMA-BUF）；rk524 的稳定样本中 721 个不同对象均为 638976 字节，重入样本中该组增至 772 个。目标依赖 hwcontext_rkmpp.c 按宽高各乘 5/4 后向上对齐至 64；四格 1280×720 输出中单格为 640×360，NV12 对应 832×512×12/8=638976。以当前 libavutil 在目标机执行 acceptance/rk587/surface（PID 4145703），通过 av_hwdevice_ctx_create、av_hwframe_ctx_init 和 av_hwframe_get_buffer 实际分配一个这种规格的 DRM PRIME 帧。只含一个 DRM 对象；描述符报告和 fstat 实测均为 638976 字节，inode=117009544，退出 0。这给出单格硬件帧的已验证大小特征；仍需将真实 CLI 分配的对象关联至具体池及其持有者。
