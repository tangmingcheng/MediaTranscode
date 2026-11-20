# RKMPP 四源重入的实际 H.264 载荷

rk542 使用 rk531 验收记录中的两段 Bash 和五条 PowerShell 命令，仅把运行标识 rk531 替换为 rk542。目标机执行 `nohup bash acceptance/rk542/run.sh >acceptance/rk542/runner.log 2>&1 &` 以及 `nohup bash acceptance/rk542/reentry.sh >acceptance/rk542/reentry-runner.log 2>&1 &`。源规格、所选音频 2、CLI 与 50 Mbps / 100 ms 出口配置沿用。VLC PID 36664；初次源 PID 2402923、2402924、31752、3060，均自然退出 0；CLI 2402925，监控 2402927。四源重入 PID 2421028、2421029、4908、38776，CLI 自然失败后按 PID 清理，两个目标机源均返回 255。

目标机额外执行 `tcpdump -i eth0 -s 0 -U -w acceptance/rk542/egress.pcap 'udp and dst host 192.168.96.122 and dst port 62024'`（PID 2408472）。抓取覆盖初次输出后段、黑屏阶段和重入失败。82545 个包，内核丢包 0，抓取范围内 RTP 序号连续。离线按 RTP、188 字节 TS 和视频 PES 拆包，去除 PES 头与 adaptation field，按 Annex B 起始码统计。完整的 295038 字节 AU 仅有一个 type 1 NAL，起始码占 4 字节。第二个编码包报告 222375 字节，线上只收到前 109466 字节，已见部分同样是 type 1。首个大帧无 filler NAL；第二帧未发部分无法归类。普通编码包在 FFmpeg rkmppenc.c 使用 mpp_packet_get_length 分配并复制。

从首个大帧开始至下一视频 PES 开始，235 个 RTP 包间隔累计 96.934 ms，最大两个间隔为 5.690、4.756 ms。该指标包含其他 PID，测量点为发送端 eth0 抓包。CLI 因 unpublished_AU_conservative_possible_report_allowance 拒绝剩余工作而退出 1，available=153168847808 ns，deadline=153173674154 ns，duration=19047680 ns，缺口 14.221334 ms。尚不能把全部包间等待归因于前缀边界。

VLC 快照 01201 显示四格有效画面。对 VLC 录制执行 `ffmpeg -hide_banner -nostdin -i out/acceptance/composition-rk542-received.ts -map 0:a:0 -af silencedetect=noise=-50dB:d=1 -f null NUL`，119.630385 秒起静音，直到录制终点 145.841066 秒。当前结果未验证音频重入或持续 A/V 漂移。监控峰值 RSS 71780 KiB，ps 累计平均 CPU 最高 151%。本轮未通过，暂缓打包。

## rk543 发送时刻的可观测边界

发送器 markSubmitted 将下一报的最早时刻设为上次成功返回时刻加报文服务时长。目标机用 Python UDP socket 开启 SO_TIMESTAMPING（TX_SOFTWARE、SOFTWARE、OPT_ID、OPT_TSONLY），每次 sendto 前后读取 time.time_ns，再以 recvmsg(MSG_ERRQUEUE) 读取首个软件时间戳。回环 128 次单字节收发全部核对，软件时间戳均在用户态两次取时之间。eth0 向 T-ROG 临时端口 64943 发送 128 个 1316 字节报文，间隔 1 ms；128 个软件发送时间戳也均位于区间内，发送前取时至软件时间戳的中位数 36459 ns，软件时间戳至返回后取时中位数 8167 ns。Windows UDP 接收命令在 45 秒接收超时后退出，未取得完整接收计数。eth0 的结果仅证明目标机发送侧观测。此次临时 socket 随进程关闭，未生成媒体或抓包文件。

该测量包含 Python 调用开销，软件时间戳也不代表网卡实际发出。把用户态调用起点作为提交时刻会将入栈前的时间提前记入服务；本次数据不足以支持如此修改。RK542 的实际缺口仍需在原规格重入路径内消除。
