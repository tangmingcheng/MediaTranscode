# RKMPP 四源启动释放提交与硬件传输复验 rk600

复用 [rk593 的实际命令和脚本](realtime-composition-rk593-validation.md)，标识替换为 rk600。采用 b7b1d124 增量构建。目标 runner 291256，源 291258/291259，CLI 291260，监控 291262；Windows 源 28840/11316，VLC 20008。

首次启动时节点 43 HardwareTransferNode 退出，CLI 最终退出 1。原始错误为 “Hardware transfer has no active preparation feed”。该源的释放节点 40 与准备节点 44 已开始处理；失败时 transfer 输入边 51 上有 8 帧，峰值 15 帧。此错误点已通过 generation 和 releaseIdentity 匹配，和 rk598 首错不同。日志没有打印该次快照的枚举值。最终 encodedPacketsPushed=0，workerErrors=2，峰值工作集 54145024 字节；7 秒进程采样为 18.1%（单核口径）。未形成 VLC 画面、音频、漂移或前缀提交样本。两端测试源按 PID 清理，目标源退出 255。未执行重入。
