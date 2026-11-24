# RK641 四源 H.264/HEVC RTP 转 H.264 3840×2160p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP

目标机执行 bash run.sh。复用 [RK636](realtime-composition-rk636-validation.md) 的 realtime CLI、原始四路 FFmpeg 120 秒源、VLC 和监控命令，将运行编号改为 rk641，CLI 改用 --width 3840 --height 2160。部署仍为 --egress-capacity-bps 50000000 --maximum-wire-residence-ms 100。当前增量构建含 b003d78d 的前缀身份关联。本轮验证四源组成 4K 输出，输入保持原有规格。

runner 3613370、源 3613373/3613374、CLI 3613375、监控 3613377、Windows 源 21856/35124、VLC 39260。MPP 已设置 3840:2160，首个视频 AU 序号 1 产出 349200 字节，emit/ready/dispatch 为 7949087918/7965540956/8049087918 ns。第三前缀 last_publication=11 与发送侧 planning_publication=11 对应，范围 [170,255)。其前两个前缀发布到提交合计 53.487035 ms，提交到恢复合计 0.252879 ms。第三前缀中已计费的 65 报累计服务 14.102400 ms、起发迟到 7.940910 ms、提交区间 3.362682 ms，服务间隙为零。

首错节点 102、报文 244，在 reserve 阶段即无法满足物理间距：上一报提交完成 8048835956 ns，下一报最早 8049052916 ns，最迟 8048870958 ns，差 181958 ns。至协议完成需 216960 ns，pacer 已用 6250000 B/s。此时 wire queue 驻留平均 25.749064 ms。与 RK638 的提交前迟醒路径不同。当前 AU 无需发生源重入即可复现；首帧不能单独证明所有 4K 设置都不可行。

CLI 自然退出 1，workerErrors=2，峰值工作集 68993024 字节，filtered_phase_ns=11338。整机口径进程 CPU 43.229167% 仅一个样本，不能评估稳态。VLC 接收录制 0 字节，没有画面或音频验收证据。测试中止后按身份清理源，目标机两路退出 255，VLC 经 RC quit；未执行重入。
