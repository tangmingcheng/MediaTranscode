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

容量规划复核：MediaCompositionSourceCapacityPlanner::plan 使用同一 increment 扩展获取期和输出包槽位，并令普通队列槽位为 1+increment、显示槽位为 2+increment。MediaCompositionBatchAdmissionSolver::solve 在声明的合法域内搜索满足存储上限的最大候选；fits 的容量比较为 sourceBytes() <= available。这个比较没有纳入进程 FD 软限或 RGA 释放围栏所需 FD。故通过该存储准入不能证明描述符容量足够。rk590 的活动采样为 933 个 FD，距软限仅余 91；全失源后实测 238 个 FD。这些数是运行快照，不能作为静态预留量，也不能从中把 194 个对象直接归给某条边。若实现按 FD 的准入，需区分各硬件池中同时存活的唯一对象、对象对应的 FD 数及其他在途资源；共享帧引用不能按边重复计费。
