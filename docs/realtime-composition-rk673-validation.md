# RK673 四源 4K30 精简监控对照

复用 [RK672](realtime-composition-rk672-validation.md) 的脚本、采集与 Windows 命令，仅改编号为 rk673，并从 run.sh 的每秒监控循环移除 { date -Ins; ls -l /proc/$cli/fd; cat /proc/$cli/net/udp; } >>socket-monitor.log 2>&1;。保留时间、ps 进程 CPU/RSS/VSZ、内部漂移及结束时 UDP 计数。四源与 3840×2160p30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP 输出，50 Mbps、100 ms 均同 RK672。跟踪 1734105、启动命令 1734106、目标源 1734109/1734110、CLI 1734111、监控 1734113，Windows 源 2628/19100、VLC 13408。

发送线程 1734487，16 个私有事件 fd，保留 92213 个事件，报告丢失 0。视频 AU 841（284117 B）复用输入就绪比 emit 早 9.599558 ms。活动批次已提交 36 报，服务累计 7.810560 ms、起发迟到 20.981726 ms、提交区间 2.424658 ms。在序号 27484，线程于 790557072926083 ns 切出，790557073140461 ns 被唤醒，790557090154238 ns 在 CPU 0 切入。唤醒至切入 17.013777 ms，占该报起发迟到 17.086739 ms 的 99.57%。切换前 TID 1734133，身份未核实。去掉文件描述符与 UDP 表扫描后仍可复现长排队。目标登录环境的根 CPU 组和 user.slice 事后读取 CFS quota 均为 -1，user.slice 的 nr_throttled 为 0；未直接读取故障线程当时的调度组。

序号 27499 在提交前超期 177.934 µs；CLI 自行退出 1，workerErrors=2，平均整机进程 CPU 21.327368%，峰值工作集 55066624 B，末次 filtered_phase_ns=11338。VLC 经 RC quit；ffprobe 录制时长 27.702689 秒，3840×2160 H.264、44100 Hz AAC，离线 volumedetect 为 -17.8 dB。未覆盖重入；此次对照无法将多个样本的运行时长差异归因于移除扫描。
