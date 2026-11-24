# RK645 四源 H.264/HEVC RTP 转 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 的 RGA 画布执行

RGA 对每个同步写入批次复用目的句柄，仍逐源校验 DRM 几何，每次源操作和最终目的释放都保留错误，原操作错误优先。句柄的最长生命周期是本次 batch.visit。四格齐全时预检导入目的 5 次，执行导入 1 次，原实现两阶段各 5 次。对应 [Rockchip librga FAQ 1.10](https://github.com/airockchip/librga/blob/main/docs/Rockchip_FAQ_RGA_EN.md) 的重复使用已导入句柄做法。两个独立审查均通过执行阶段复用。Windows 使用自己的画布 adapter，未触及共享接口。目标备份 out/rollback/rga-645/original.cpp，当前 Release 库及 CLI 已增量编译链接。

执行 bash run.sh，两端四源 FFmpeg、CLI、VLC、监控完全沿用 [RK641](realtime-composition-rk641-validation.md)，轮号替换为 rk645；未启用 rc_debug 或探针。runner 3677018、目标源 3677020/3677021、CLI 3677022、监控 3677024、Windows 源 29024/39020、VLC 17552。

首错节点 96，视频 AU 13 编码 4693 字节，协议 payload 4888 字节。ready=5042199698 ns，dispatch=4985451388 ns，就绪晚 56.748310 ms。与 AU 12 的 scheduled_created 相隔 195.986059 ms。AU 13 的编码 send_begin/end=698132868660655/698132884131116 ns，receive_end=698132884148907 ns。该轮也出现一条较早的 canvas_compose_correlated（begin=698132628794491），墙钟 22.336203 ms，线程 CPU 2.533415 ms，黑底复制 6.674698 ms，四格复制共 14.096112 ms；该样本不能归到失败帧。仅凭本轮不能确定总体提速，也不能把 196 ms 空档归因于画布。

CLI 自然退出 1；workerErrors=1、短程平均整机 CPU 43.998812%、峰值工作集 58413056 字节、filtered_phase_ns=9070。目标源清理退出 255；Windows 源清理，VLC 经 RC quit，录制 0 字节，无音画或重入验收。RK644 在逐帧日志开启时发现的就绪迟到，这次在关闭日志时也有实测样本。
