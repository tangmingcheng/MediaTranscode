# RK655 四源 H.264/HEVC 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP

75eb1a7c 的目标机 Release 增量构建 355/355 完成，退出 0。[RK654](realtime-composition-rk654-validation.md) 的四源 FFmpeg、realtime CLI、Windows VLC、CPU/RSS 监控及输入参数保持，运行号换为 rk655。目标执行 setsid nohup bash run.sh </dev/null >runner.log 2>&1。启动器 919635、目标源 919640/919641、CLI 919642、监控 919644、Windows 源 32896/34476、VLC 17932。

CLI 自行退出 1，错误为 “realtime video graph preflight failed: InvalidArgument: prepared canvas production contract differs”。最后一次 ps 采样 elapsed=5 s、CPU=46.4%（单核口径）、RSS=56652 KiB。接收 TS 为 0 字节，无视频、音频或漂移证据。目标两源清理后退出 255，未开始重入。

准备阶段得到的覆盖标记为真，资源 binder 和 aggregate node claim 都从已有 geometry 与 storage 重新构造 plan，顶层新字段被值初始化为假。此前源码审查漏查两处组装点；真实预检正确拒绝契约差异。修正将覆盖标记随 geometry 传递，由固定 cell 几何推导，在准备层按矩形面积及互斥独立核验，adopt/claim 继续比较同一字段。两个独立智能体已复核实际传递链。此记录不证明修正后的实流通过。
