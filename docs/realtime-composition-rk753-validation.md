# RK753 四源 4K30 的 DMA32 帧分配失败

RKMPP Release CLI 首次链接缺少 mpp_user_data_unref 等符号，原构建会话增量重试链接退出 0。实流命令同 [RK749](realtime-composition-rk749-validation.md)，将 rk749 替换为 rk753，无锁探针。CLI 750561，目标源 750559/750560，监控 750563/750564，本机源 35320/10448，VLC 26852。

CLI 退出 1。MPP group 48 请求 5136384 字节失败，rkmpp_drm_pool_alloc 返回 -1，scale_rkrga 无法获取输出帧，最终 av_buffersink_get_frame(video) 返回 -12。内核同时记录 mt-n93 的 order:0 GFP_DMA32 分配失败。按进程 fdinfo 的 exporter 与 inode 去重，每次独立采样，尾部五次 system-dma32 同尺寸缓冲数分别为 2、161、448、503、575；末次合计 2953420800 字节（逻辑缓冲大小）。该口径不等于驻留集大小，也不直接证明跨进程泄漏。CLI 平均单核口径 CPU 217.107961%，峰值工作集 68726784 字节，droppedBuffers=0。清理后目标源退出 255。VLC 录制 0 字节，无快照、重入或持续漂移结果。此轮首错位于视频缩放输出分配，无法验证新发送诊断分支。
