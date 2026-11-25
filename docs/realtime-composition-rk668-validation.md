# RK668 四源 4K30 RTP 合屏首包与稳定期发送诊断

使用 e16b3d42 的 RKMPP realtime CLI。命令和目标机 run.sh 内容沿用 [RK593](realtime-composition-rk593-validation.md)，编号改为 rk668，输出端口 42024，画布 3840×2160；以 setsid nohup bash run.sh </dev/null >runner.log 2>&1 启动。四源 H.264/H.264/H.264+AAC/HEVC，输出 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP，50 Mbps 出口、100 ms 驻留。启动命令 PID 1567859，目标源 1567869/1567870、CLI 1567871、监控 1567873，Windows 源 3000/34748、VLC 24020。

首个可发布 AAC 包之前成功提交 3 帧、跳过 1 个 priming 包。单调时钟首次提交返回、首次接包、可发布包就绪依次为 788302177013198、788302208281624、788302240972828 ns。首尾相距 63.959630 ms，包含帧间等候及线程执行。视频头先到，音频头比视频头晚 14.651279 ms。该次启动成功，此观测不能作为跨配置的固定预卷值。

CLI 在稳定输出期间自行退出 1，workerErrors=1。该 AU 尚未发布的尾部为 187436 TS 字节，共 143 报，媒体所需 30.904960 ms，RTCP 余量 0.015360 ms，剩余 20.787110 ms，缺口 10.133210 ms。未覆盖重入。进程平均占整机 CPU 21.216330%，峰值工作集 59269120 B，末次 filtered_phase_ns=11338。Windows VLC 经 RC quit，ffprobe 录制时长 41.682433 秒，3840×2160 H.264、44100 Hz 双声道 AAC；离线 volumedetect 均值 -17.5 dB。目标两源自然退出 0。MediaTsAcceptedWorkPlanner::validateTail 在每次尾部准入时传入固定 publication=0。emitPendingThrough 在已有前缀提交后也会再次检查尾部；因此此处无法判断该 AU 此前发布过几个前缀。下一轮应在清理前提取同一 generation、stream、canonical_sequence 的 ts_prefix_commit_summary（published、completed 及累计耗时）和复用输入就绪记录。
