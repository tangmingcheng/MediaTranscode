# RK763 四源 4K30 协议发送期限与 DMA32

复审版 71f243b5 在目标机增量 Release 构建成功。初版链接曾缺 mpp_user_data_unref 等符号。既有验收环境中的 librockchip_mpp.so.1 实际指向 mpp-lineage/build/mpp；nm 确认导出符号，ldd -r 核对 libavcodec 解析到该库。复审版构建退出 0。真实 FFmpeg、CLI、VLC 命令沿用 [RK749](realtime-composition-rk749-validation.md)，将 rk749 替换为 rk763。目标源 1281435/1281436、CLI 1281437、监控 1281439/1281441；本机源 37208/15996、VLC 17844。

MPP group 48 申请 5136384 字节失败，scale_rkrga 无法取得内部帧，CLI 以 HardwareUnavailable: RGA canvas synchronous tile job 退出 1。同尺寸 DMA32 inode 最后采样 556、629。四个源各积压 104 个视频候选。批量释放边 21→24、40→43 各积压 63 帧（历史峰值 75），64→67 积压 16（峰值 54）；事件边 59→60 终止占用 0，峰值 51。各层可能共享帧引用，不能将条目数直接相加作为物理内存用量。

平均 CPU 单核口径 262.172830%，峰值工作集 77119488 字节，droppedBuffers=0。目标源清理退出 255，VLC 录制 0 字节，没有快照。本轮首错来自硬件表面分配；没有取得足以判定协议期限调整后持续发送或四源重入通过的证据。

## 停测后核对 DMA 堆

CLI 与源退出后只读采样。系统页为 4096 字节，zone DMA 有 953465 个 managed 页，zone DMA32 的 managed 为 0；系统同时存在 system-dma32 和 system 堆。全局 dma_buf/bufinfo 此时没有 system-dma32 活对象，/sys/kernel/dma_heap/total_pools_kb 报 3514652，MemAvailable 为 6514372 kB。池统计跨堆，采样晚于分配失败，不能用它推断失败瞬间的可用 DMA32 或认定引用泄漏。

目标 FFmpeg 的 hwcontext_rkmpp.c:104 默认请求 MPP_BUFFER_FLAGS_DMA32，支持设备选项 dma32 清除此标志；rkrga_common.c:1043 优先选择 RGA3。驱动实际报告两颗 RGA3 和一颗 RGA2。仓库 MediaRgaCanvasAdapter 使用 importbuffer_fd，清黑采用预制黑帧 blit；这只证明画布调用方式，尚未证明解码、缩放、画布及编码的全部表面均可由高地址内存支持。Rockchip 对 RGA2 独占操作和格式明确要求低地址内存，不能仅凭机器有 RGA3 就全局切换堆。[Rockchip RGA FAQ](https://github.com/airockchip/librga/blob/main/docs/Rockchip_FAQ_RGA_EN.md)

后续应针对实际格式、步幅和可执行核心核对缩放输出表面的所有消费者，再判断是否可独立使用普通堆。保留低地址消费者的原有契约。候选数 104 是运行时占用；规划器对显示点使用源队列容量，对规范时间线使用源队列与输出提前量折算帧数加一的较大值。当前记录未同时保留源的规划容量与消费游标停顿原因，不能断定 104 即硬上限。
