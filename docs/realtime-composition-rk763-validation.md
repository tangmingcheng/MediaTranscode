# RK763 四源 4K30 协议发送期限与 DMA32

复审版 71f243b5 在目标机增量 Release 构建成功。初版链接曾缺 mpp_user_data_unref 等符号。既有验收环境中的 librockchip_mpp.so.1 实际指向 mpp-lineage/build/mpp；nm 确认导出符号，ldd -r 核对 libavcodec 解析到该库。复审版构建退出 0。真实 FFmpeg、CLI、VLC 命令沿用 [RK749](realtime-composition-rk749-validation.md)，将 rk749 替换为 rk763。目标源 1281435/1281436、CLI 1281437、监控 1281439/1281441；本机源 37208/15996、VLC 17844。

MPP group 48 申请 5136384 字节失败，scale_rkrga 无法取得内部帧，CLI 以 HardwareUnavailable: RGA canvas synchronous tile job 退出 1。同尺寸 DMA32 inode 最后采样 556、629。四个源各积压 104 个视频候选。批量释放边 21→24、40→43 各积压 63 帧（历史峰值 75），64→67 积压 16（峰值 54）；事件边 59→60 终止占用 0，峰值 51。各层可能共享帧引用，不能将条目数直接相加作为物理内存用量。

平均 CPU 单核口径 262.172830%，峰值工作集 77119488 字节，droppedBuffers=0。目标源清理退出 255，VLC 录制 0 字节，没有快照。本轮首错来自硬件表面分配；没有取得足以判定协议期限调整后持续发送或四源重入通过的证据。
