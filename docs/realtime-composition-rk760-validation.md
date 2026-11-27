# RK760 四源 4K30 普通逐帧边背压与 DMA32 分配失败

实际 FFmpeg、CLI、VLC 命令沿用 [RK749](realtime-composition-rk749-validation.md)，标识替换为 rk760。目标 Release 增量链接成功，四源预检通过。CLI 1115749，目标源 1115747/1115748，监控 1115751/1115752，本机源 34780/29464、VLC 26572。

四路解码到缩放、缩放到启动输入、硬件转移到准备、准备到聚合的普通逐帧边，历史峰值均为 1。批量释放到硬件转移的四条边 21→24、40→43、64→67、88→91 在终止时分别为 44/44、44/44、33/44、37/37（残留/历史峰值）。四路聚合候选各 43 项。这些是引用计数，不能跨边换算物理峰值。

同尺寸 DMA inode 末三次采样 347、531、620。MPP 报 DMA heap ioctl alloc failed for Cannot allocate memory，group 48 的 5136384 字节申请失败。缩放滤镜报 RGA blit failed: -12。最终 CLI 首错为 HardwareUnavailable: RGA canvas synchronous tile job，退出 1。CPU 单核口径平均 234.255722%，峰值工作集 74174464 字节，droppedBuffers=0。清理后目标源退出 255，VLC 录制 0 字节、没有快照。本轮验证普通逐帧边限流生效；未通过物理内存、四格、重入及持续漂移验收。
