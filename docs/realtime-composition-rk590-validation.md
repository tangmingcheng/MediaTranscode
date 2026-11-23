# rk590 四源 RKMPP 帧池实机归属与重入失败

使用 [rk584 的 CLI、FFmpeg、VLC 命令](realtime-composition-rk584-validation.md)，标识换为 rk590。目标机运行 nohup bash acceptance/rk590/run.sh，首轮源自然结束且四池占用归零后运行 nohup bash acceptance/rk590/reentry.sh。首轮目标源 4165373、4165374 和 Windows 源 9264、17700 均退出 0，CLI 4165375，监控 4165377，VLC 12624。重入源 4176166、4176167、29900、9628 于 CLI 自然退出 1 后清理，VLC 通过 RC quit 退出。

仅对目标 CLI 在其工作目录使用 LD_PRELOAD="$PWD/count.so"。临时包装器调用原 av_hwframe_get_buffer，成功返回 640×360 DRM PRIME 单对象帧时，以 fstat 读取 inode、大小并记录单调时间及 AVHWFramesContext 地址。owners.py 读取记录，以 inode 和 638976 字节的大小与本 CLI 当时 /proc/PID/fd 中的对象求交集。记录开销会影响时序，本轮用于归属诊断。

| 单调时间（秒） | 全部 FD | 该大小的存活 inode | 可对应到池 | 四个首轮主要池的存活对象数 |
|---|---:|---:|---:|---|
|608542.059|933|695|695|194、194、175、132|
|608620.022|626|388|388|194、194、0、0|
|608637.217|238|0|0|0、0、0、0|

三次逐项 stat 均无消失项，CLI 自身 FD 软限 1024、硬限 1048576。以各池首次借帧为起点，四池最后首次出现新 inode 分别为 0.899、0.901、0.804、1.674 秒（前两项与相同数量的两池对应）。运行 44 秒时各池已分别累计借用 1308、1308、1287、1242 次。重入前四池观测到的首轮对象已全部释放；重入开始后观察到两个新池地址，分别返回过 16、15 个不同 inode。本轮可定位首轮缩放规格帧池的集中增长，无法从池地址识别最终持有帧引用的 DAG 节点。

发送器序列 120705 因 GBRA 原始完成期限被拒；上一包 120704 已提交。not_before_ns=142415615012，not_after_ns=142415491598，单包起发窗口缺口 123414 ns。workerErrors=2，进程整机口径平均 CPU 18.559397%，峰值工作集 78303232 字节。末条音频漂移 generation=1、sequence=4056、filtered_phase_ns=18142。VLC 快照 00301 四格亮度均值 51.5、51.5、50.6、46.5，03901、04201、04501 均全黑。离线执行 ffmpeg -hide_banner -nostdin -i out/acceptance/composition-rk590-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL，录制 135.98 秒，97.687211 至 135.975125 秒静音。同会话恢复未通过。
