# RK669 四源 4K30 合屏稳定期发送预约失败

沿用 [RK668](realtime-composition-rk668-validation.md) 引用的 RK593 脚本及 Windows FFmpeg/VLC 命令，将编号改为 rk669。目标机 setsid nohup bash run.sh，启动命令 PID 1597156，源 1597161/1597162、CLI 1597163、监控 1597165；Windows 源 34812/13080、VLC 11040。输出 3840×2160p30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP，出口 50 Mbps、驻留上限 100 ms。

同一 generation=1、video、canonical_sequence=1261 的输入和前缀记录已对齐。该帧编码包 303918 B，复用就绪比 emit 早 10.054798 ms。中止时发布 3 个前缀、提交完成 2 个；已完成的两个前缀从发布到协议提交累计 83.303757 ms，最长 44.440804 ms；提交到复用恢复累计 0.195129 ms。首错为节点 102 发送器；序号 40649 的最早预约 46426937069 ns，最晚 46426907756 ns，冲突 29313 ns，前一已提交序号 40648。因此该帧虽已提前复用就绪，实际服务进度已不足以在原截止时间完成；单次超差不等于全帧仅需增加对应时长。未核定长前缀内具体哪个等待或系统调用贡献最大。

CLI 自行退出 1，workerErrors=2，进程平均整机 CPU 21.856982%，峰值工作集 59658240 B，末次 filtered_phase_ns=9070。AAC 首个可发布包前成功提交 3 帧，跳过 1 个 priming 包。经 RC quit 关闭 VLC 后，ffprobe 得到 41.843389 秒 3840×2160 H.264 和 44100 Hz 双声道 AAC，离线 volumedetect 均值 -17.5 dB。未覆盖重入。

### 序号 40649 的预约复算

原始错误中 previous_submitted_sequence=40648，last_observed_ns=46426720109，theoretical_arrival_ns=46426937069，差值 216960 ns，恰为 1356 个线速字节在 50 Mbps 下的一次服务间隔。本包 deadline_ns=46427124716，减去同样的服务间隔得到最晚提交时刻 46426907756 ns。两侧相差 29313 ns。该次预约在局部 pacing controller 就已失败，尚未尝试本包的共享出口许可。两个控制器各以提交完成时刻计算下一次可用时间，调用链分别检查下界，此处没有将两个间隔串行相加。

发送器在取得共享许可和代际提交许可之前记录 submitObservedAt，返回网络提交后采样 physicalCompletedAt。因此 total_submit_interval_ns 同时覆盖提交前的许可检查和传输调用；后续归因需要使用同批时序，不能将该累计项全部解释为 sendmmsg 耗时。
