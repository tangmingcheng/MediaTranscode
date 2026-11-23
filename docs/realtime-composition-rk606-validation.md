# rk606 四源 H.264/HEVC RTP 转 720p30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP 发送线程亲和力对照

沿用 [rk593](realtime-composition-rk593-validation.md) 的 FFmpeg、独立 CLI、VLC、监控命令，标识替换为 rk606，目标执行 bash run.sh、bash reentry.sh。目标机 CPU 0–3、4–5、6–7 三组均使用 interactive governor，最高频率分别为 1800、2256、2304 MHz；代表核的 cpu_capacity 为 414、1002、1024。测量目标为 CPU 放置对发送的影响。系统调频、实时预算、进程其余线程和发送契约均沿用原值。

runner 492603、源 492610/492611/20528/36816、CLI 492612、监控 492614、VLC 2524。运行日志注册节点 102 为 ScheduledDatagramSender，ps -T -p 492612 确认 mt-n102 的 TID 492885。taskset -pc 492885 初始 0–7，chrt -p 492885 为 SCHED_OTHER 优先级 0，一次 /proc/492885/timerslack_ns 读回 1 ns。第 66 秒复核 /proc/492612/task/492885/comm 后执行 taskset -pc 6,7 492885，立即以及重入前读回 Cpus_allowed_list 均为 6–7。线程退出即解除本次设置。

首轮媒体仍在运行时，两段相邻采样分别位于改变亲和力之前和之后。用 /proc/492885/schedstat 的等待时间与调度次数增量，以及 /proc/492885/sched 的 se.nr_migrations 增量计算。前段调度 21062 次、迁移 10398 次、运行队列等待 843.489 ms；后段调度 45171 次、迁移 5255 次、运行队列等待 1512.470 ms。按调度次数归一化，迁移比从 49.4% 降至 11.6%，等待从 40.05 降至 33.48 µs/次。两个时间段的输入画面和负载不同，不能从该变化推导重入批次的因果收益。

VLC 原生 01201 快照四格灰度标准差 14.90、14.91、21.08、14.88。首轮四路源自然退出 0，03901 全幅亮度 [0,0]。同一 CLI 重入 runner 504844，源 504845/504846/3368/36308。CLI 自然退出 1，首错 TS accepted-work admission check exceeds original deadline，pending_media、publication=0。视频 AU 4626/4627 为 371289/247246 字节；前包前缀发布至协议提交累计 93.479342 ms。后包从适配完成至进入复用等待 79.695227 ms，ready_master_ns=158784447057，deadline_ns=158817564878，刚准备好时仅余 33.117821 ms，已小于尾部服务需求 41.671680 ms。准入时 available_ns=158786923642，差额扩大至 11.030444 ms。当前 AU 尚未开始提交，其自己的发送等待无法消除已形成的缺口。复用器前排队和前一大帧占用仍是定位对象。本次证明仅限制发送线程在 6–7 核不足以消除失败，不能支持产品硬编码核号。

平均整机口径 CPU 17.869234%，峰值工作集 61247488 字节，encodedPacketsPushed=51742，末次 filtered_phase_ns=11338。按 rk602 相同 silencedetect 命令分析录制，119.648980–153.897438 秒静音至尾。按精确 PID 清理重入源，目标源退出 255，VLC 经 RC 42120 quit。重入未通过。

## 复用写入前等待的归属

本轮 AU 4626 的 write_entered_steady_ns=615673131265799。AU 4627 的 adapted_created_steady_ns=615673154659624、write_entered_steady_ns=615673234354851。前一帧从进入复用到后一帧适配完成最多占用 23.393825 ms；前一帧各前缀发布到提交的区间互不重叠，均在后一帧进入复用前结束。因此 93.479342 ms 中至少有 70.085517 ms 位于后一帧已经适配且尚未进入复用的窗口内，占 79.695227 ms 等待的至少 87.9%。前帧提交后到复用恢复的合计仅 0.424676 ms。单独消除这项恢复耗时也无法填补后帧准备好时的 8.553859 ms 服务缺口。

对应实现中，MediaTsMuxSession 持有一个 pending emission，completePending 要求游标已完成才提交时钟事务。MediaMpegTsProtocolDatagramBatchBuffer::waitForCommit 在共享 series 锁下检查前缀事务；MediaWireGlobalSequenceState 的准入同时检查 commitBeforeNextReservation 和在途额度。即便剩余额度足以容纳下一批，只要串行标志开启且已有预约，该检查仍会阻止再预约。资源规划器校验该标志，RTP materializer 也校验它。放开单个检查无法提供有界的多预约管线。此次实测没有区分前缀内各报文的等待、发送和协议工作，提前允许后帧写入能节省的物理发送时间仍未得到证明。
