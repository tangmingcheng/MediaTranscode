# RK636 四源 H.264/HEVC RTP 至 H.264 720p30 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP 的 100 ms 重入

目标采用已核验并编译的 44734e26 共享复用器与 d5d5cdde 准入诊断。按 RK634 的 bash run.sh、bash reentry.sh、两端 FFmpeg、CLI、VLC 和监控命令，将编号替换为 rk636，--maximum-wire-residence-ms 恢复 100；出口 50 Mbps。未使用观测探针或临时队列。首轮 runner 3443013、源 3443015/3443016、CLI 3443017、监控 3443019、Windows 源 14964/37744、VLC 23532。重入 runner 3454188、源 3454190/3454191、Windows 源 16236/29140。两轮八个源全部自然退出 0。

VLC 原生快照第 301、3601、4501、8101 帧依次验证四格、全黑、四格、全黑；两次四格亮度标准差为 14.96/14.96/20.90/14.89、36.44/47.12/24.42/17.42。第二次全失源后 CLI 保持输出，经核实 PID 与 media-id 后 TERM，CLI 退出 0，VLC 经 RC quit。接收录制 298.43 秒，以 FFmpeg -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL 测得静音区间 114.787438–148.500862 和 266.180023–298.431224 秒。两轮内未见超过一秒的其他静音。末次滤后相位 6802 ns，workerErrors=0、deadline_misses=0，进程平均占整机 CPU 18.777865%，峰值工作集 68325376 字节。本轮独立 CLI 功能回归通过，未触发运行时期限缺口诊断，未抓取物理出线突发证据。偶发失败不能凭单次通过关闭。

核验准备规划数据流时确认：编码器单 AU 缓冲容量与码控突发估值分别经 maximumAccessUnitPayloadBytes/maximumBurstPayloadBytes 映射为 wire.maximumAtomicWireBytes/wire.burstWireBytes。运行时 MediaTsPendingEmission 使用实际剩余 TS 包数和每报 TS 包数构造未发布尾部，再经 MediaTsAcceptedWorkPlanner::validateTail 核对原期限。前者用于存储容量，后者是预计需求，两者不能直接代替该次实际发送工作量。
