# rk556 四源 RTP 转 H.264 720p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 重入跟踪

采用 [rk557](realtime-composition-rk557-validation.md) 的相同程序、运行库、源规格与本机收流路径，CLI SHA-256 为 01d6c3e402e6ad771b7adaa055cc7621027cded54176954efc279b65c28c01a8。[rk531](realtime-composition-rk531-validation.md) 两份 Bash 及五条 Windows 命令中的运行号改为 rk556，Bash 的 LD_LIBRARY_PATH 前置 out/dependency-work/ffmpeg-retry/libavcodec 的绝对路径。首轮执行 nohup bash acceptance/rk556/run.sh >acceptance/rk556/runner.log 2>&1 &。源 PID 3262829/3262830/33440/27504 全部自然退出 0；CLI 3262831、监控 3262837、VLC 33604。失源后第 131 秒 CLI 仍运行，RSS 61960 KiB。重入执行 nohup bash acceptance/rk556/trace-reentry.sh 3262831 3263314 >acceptance/rk556/trace-runner.log 2>&1 &，目标源 PID 3273501/3273502，Windows 源 PID 30096/32200。CLI 自然退出 1 后清理重入源，目标源退出 255。对 VLC 录制执行 ffmpeg -hide_banner -nostdin -i out/acceptance/composition-rk556-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL，119.604785 至录制终点 137.879637 秒静音，第二代持续音频未验证。

## 实际采集

创建独占实例 /sys/kernel/tracing/instances/mt-rk556，写 tracing_on=0 和 trace_clock=mono。确认 /proc/3262831/task/3263314/comm 为 mt-n102。sched_wakeup 限定 pid == 3263314，sched_switch 限定 prev_pid == 3263314 || next_pid == 3263314，raw_syscalls/sys_enter 和 sys_exit 均限定 common_pid == 3263314 && id == 269。逐项读回过滤器后打开这四项事件。trace-reentry.sh 检查进程身份和采集关闭状态，启动 cat trace_pipe 到本轮 kernel.trace，开启 tracing_on，后台运行同目录 reentry.sh，每 0.1 秒检查 CLI 和源脚本 PID；任一结束即关闭采集，等 0.2 秒，结束并回收读取进程，保存 per_cpu/cpu*/stats。采集结束已删除独立实例。未调整发送线程 CPU 策略。

记录 3194 条，覆盖 mono 596659.011885–596660.349931 秒，八核各自 overrun、commit overrun、dropped events 均为零。以下按内核微秒时间戳与应用 steady ns 的交集计时。通过 sched_switch 的 prev_state 及 wakeup/switch-in 划分睡眠、可运行和运行；系统调用墙钟区间包含在这些状态内。

| 已完成前缀 | 持续 ms | 睡眠 ms | 可运行待调度 ms | 运行 ms | sendmmsg 累计 ms | 完整调用 / 返回 |
|---|---:|---:|---:|---:|---:|---|
| 前一视频 4145 最长前缀，596660199183212–596660240592421 ns | 41.409 | 28.524 | 2.155 | 10.730 | 3.972 | 87 次均返回 1 |
| 当前视频 4146 最长已完成前缀，596660294336591–596660320367412 ns | 26.031 | 16.892 | 1.190 | 7.948 | 3.119 | 85 次均返回 1 |

4145 共发布并完成三个前缀，累计 90.753512 ms；4146 发布两个，完成一个。sender 随后拒绝报文 120275：上一个已提交序号为 120274，最早允许时刻 142364224397 ns，最迟允许时刻 142364045634 ns，相差 178763 ns，该报文没有进入 sendmmsg。前缀原始期限与完成上限均为 142364262594 ns；服务时长 216960 ns。与 rk557 提交返回后超限为不同现场。

最后 75 个 sendmmsg 返回全部为 1，第一至最后间隔 22.987 ms。最大间隔 757 µs：在 mono 596660.321175 返回，.321323 线程以 S 状态离开 CPU，.321827 唤醒（504 µs），.321835 获得 CPU（8 µs），.321893 开始下一次 sendmmsg，.321932 返回（39 µs）。两个已完成前缀中最长的成对唤醒到运行间隔分别为 357、46 µs。此次主要观测耗时落在睡眠态；睡眠包含按发送节奏主动等待，采集不含该次定时器的目标唤醒时刻，因此不能把 504 µs 整体作为定时器超时。该运行未通过，未打包。

### 同一等待的目标与实际返回

[既有 rk522 原始批次记录](realtime-composition-rk522-validation.md) 保留了同一报文的两端时间。报文 123006 的目标与采样时刻相差 194793 ns；等待 API 的稳态时钟起止为 343144759531667–343144761157152 ns，历时 1625485 ns，超出请求时长 1430692 ns。下次读取主时钟时超过原目标 1442942 ns，outcome=deadline。同轮另一个报文 122897 请求 200335 ns，API 内历时 700304 ns，下一次主时钟读数比目标晚 506385 ns。因此至少在这两次普通调度的实际发送中，代码请求的是约 0.2 ms 等待，额外时间主要发生在等待 API 返回之前。这组时间包含内核等待及线程重新获得 CPU，无法仅据此拆分两者。rk522 与 rk556 不是同一运行，不能将该请求时间直接代入 rk556 的 504 µs。

失败报文的 reservation_failed 行只记录当前预约的等待计数。预约计算失败时该报文尚未进入 waitUntil；已成功预约的前序报文另在 datagram_batch_trace 汇总 wait_attempts 和最慢等待样本。后续应同时保留 active 与已完成批次的完整等待样本，并按序号和单调时间关联。

对照 rk522 的实际源码 39e292a2，Linux 定时分支在进入 wait 时先读取 steady_clock，以 waitEntered + timeout 生成绝对期限，再执行诊断、加锁、设置 timer slack 和 condition_variable::wait_until。报文 123006 的发送线程采样为 343144759526417 ns，wait 内第二个时间戳 entered 为 343144759527292 ns。两者夹住 waitEntered，差仅 875 ns。加上请求时长 194793 ns 后，实际传给 wait_until 的期限位于 [343144759721210,343144759722085] ns；API 返回时间为 343144761157152 ns，已比最晚可能期限晚 1.435067 ms。该样本的主要误差发生在绝对等待期限之后。API 返回包括线程恢复执行、重新获得条件变量互斥锁和谓词检查，无法单凭返回时间证明定时器本身晚触发。已提交版本的 Linux 等待实现与该版本在此文件无差异。
