# RK755 四源 4K30 缩放失败与聚合队列占用

按 [RK749](realtime-composition-rk749-validation.md) 完整 FFmpeg、CLI、VLC 命令运行，运行标识替换为 rk755，无分配探针。增量 Release CLI 链接成功。CLI 814643，目标源 814641/814642，监控 814645/814646，本机源 29752/3252，VLC 10228。

终止清理前，各路候选帧占用/容量依次为 45/45、45/45、45/45、17/45，共 152 个引用，容量合计 180。独立的上一次 fdinfo 采样记录 567 个同尺寸 DMA inode，之前两次为 147、487。采样不同时，引用与物理表面也非一一对应，不能把两数相减归为泄漏。仅四条候选队列的槽位不足以直接持有每个 inode 的独立帧，仍需检查上游通道、别名和池保留的空闲表面。

scale_rkrga 报 Cannot allocate an internal frame: -12，最终 FFmpegFailure: av_buffersink_get_frame(video) failed: Generic error in an external library (native=-542398533)。CLI 退出 1，目标源清理退出 255。本机 VLC 录制 0 字节，无快照。CPU 单核口径平均 281.635434%，峰值工作集 74752000 字节，droppedBuffers=0，未完成画面、漂移和重入验收。
