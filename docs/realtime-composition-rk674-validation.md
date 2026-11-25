# RK674 四源 4K30 发送线程 CPU 亲和性对照

同 [RK673](realtime-composition-rk673-validation.md) 的四源 CLI/FFmpeg/VLC 参数及 run.sh，将编号替换为 rk674。输出 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP、3840×2160p30，50 Mbps、100 ms。用 taskset -c 0-6 python3 trace.py >trace.log 2>&1 & 及 setsid nohup taskset -c 0-6 bash run.sh </dev/null >runner.log 2>&1 & 启动。trace.py 使用 RK672 脚本，在创建 rings 前核实 /proc/<cli>/task/<tid>/comm 仍为 mt-n102，保存 cpus=sorted(os.sched_getaffinity(0))，执行 os.sched_setaffinity(tid,{7}) 并打印 time.monotonic_ns() 与 os.sched_getaffinity(tid)，每个事件的 CPU 循环使用 sorted(set(cpus) | {7})。只改变本次任务的亲和性；目标机其他任务及 IRQ 仍可能在 CPU 7 运行。

跟踪 PID 1753584，启动命令 1753585，目标源 1753593/1753594、CLI 1753595、监控 1753597，Windows 源 13720/31796、VLC 10224。发送线程 TID 1754234 在 steady 790815416327457 ns 回读掩码 {7}。采样 16 个 fd，30 条事件，报告丢失 0。

首个视频 AU 402125 B，在 steady 790817193563740 ns 复用就绪，已在设置亲和性之后。emit=7041291056、ready=7075561978、deadline=7141291056 master ns。该 AU 的前缀摘要明确为 published=0、completed=0。411156 TS 字节、313 报，需要 67.788160 ms 媒体服务和 0.015360 ms 控制余量；就绪当下仅余 65.729078 ms，已缺 2.074442 ms。到准入采样又过 13.642934 ms，最终缺 15.717376 ms，observed_now 与 projected_available 相同。因失败发生在该 AU 首次发送之前，此次不能评价发送线程亲和性对稳定期排队的改善，也不能视为独占 CPU 实验。

CLI 自行退出 1，workerErrors=1，短程进程平均整机 CPU 23.829266%，峰值工作集 71639040 B，末次 filtered_phase_ns=20409。VLC 经 RC quit，录制为 0 字节，未覆盖音画和重入。

首音频头在 7042453762 ns 出现，视频头在 7070955901 ns 出现，后者晚 28.502139 ms。四源均自然退出 0。测试线程退出后其亲和性随之释放。
