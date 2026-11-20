# RKMPP 四源重入发送线程调度实测 rk534

本轮实际 FFmpeg、VLC、CLI 命令及两个目标机脚本与 [rk531 命令清单](realtime-composition-rk531-validation.md) 相同，将其中所有 rk531 替换为 rk534。目标 CLI SHA-256 c9e2e671d60101ed2ae78cbad2fd262d4b8fd4ad43eae54a387f703b1ac2821c。首轮 runner 2100776、源 2100778/2100779/2236/27180、CLI 2100780、监控 2100782、VLC 38848。VLC 原生第 1501 帧四格有画面，左下帧号 1504、PTS 50.133333。四路源均自然退出 0。同一 CLI 重入 runner 2115734、源 2115736/2115737/37324/35288。

目标机在独立 tracefs 实例 mt-rk534 中对可执行文件偏移 0x1589c4 短暂启用 uprobe，命中后核对 Tgid=2100780，移除探针。选择 mono 时钟，仅记录 sched_wakeup 的 pid=2101167 和 sched_switch 的 prev_pid 或 next_pid=2101167。此线程名为 mt-n102。

CLI 自行退出 1。失败序号 120914，最早发送时刻 141935292126 ns，最迟 141935085904 ns，差 206222 ns。失败批次已提交部分的服务时间 5640960 ns、开始迟延 1453023 ns、提交区间 1050891 ns。最长一次等待发生在序号 120905，主时钟目标 141932347989 ns，复查时刻 141932616080 ns，超出 268091 ns。内核在 350451.830666 s 记录线程从 CPU3 睡眠切出，350451.830878 s 唤醒并选择 CPU1，350451.831110 s 才在 CPU1 获调度。已唤醒至获调度约 232 µs，占本次超期约 87%。这是单次已配对事件，不能据此断言修改线程优先级就能消除整个批次的迟延。

workerErrors=2，平均整机口径进程 CPU 18.607002%。首轮第 94 秒 RSS 60824 KiB。沿用 rk531 离线 silencedetect 命令分析本轮 VLC 录制，时长 136.90 秒，119.554104 至 136.902925 秒低于 -60 dB。重入后有声内容和持续 A/V 漂移未通过。目标重入源在清理时退出 255，Windows 重入源由本轮 PID 清理，VLC 通过 RC quit 关闭。

## 当前部署的调度能力

MediaWorkerExecutionPlanner 已识别 DatagramDistribution 角色；MediaWorkerThreadRegistration 在 Windows 使用 MMCSS Distribution，在 Linux 采用 LinuxNative。目标机实际 CPU cgroup 为 /user.slice，cpu.rt_runtime_us 为 0。全局 sched_rt_period_us 和 sched_rt_runtime_us 为 1000000 和 950000，当前 shell 有 CAP_SYS_NICE。在该会话执行 chrt -r 1 /usr/bin/true 返回 EPERM、退出 1，对照 chrt -o 0 /usr/bin/true 退出 0。当前环境无法直接部署 SCHED_RR 发送线程。组内运行实时任务需要分配实时 CPU 带宽，详见 [Linux 内核实时组调度说明](https://docs.kernel.org/scheduler/sched-rt-group.html)。

单独子进程 2131760 通过 os.setpriority(os.PRIO_PROCESS,0,-1) 将自身 nice 从 0 调至 -1 并读回成功，随后退出。此结果仅证明普通调度权重可调；尚无相同媒体负载下改善重入的证据。未更改 cgroup、系统调度参数或生产线程策略。

## rk535 等待诊断聚合成本

目标机用 g++ -std=c++20 -O3 -DNDEBUG -Isrc -Iinclude acceptance/rk535/observe.cpp -o acceptance/rk535/observe 编译临时程序，三次运行 taskset -c 4 acceptance/rk535/observe。使用仓库 MediaDatagramWaitObservation::observe，每次模拟一个正常 Linux 到期样本，同时更新新建的预约统计和持续存在的批次统计；使用内存编译器屏障保留两次更新。每轮一百万个样本，预约校验和和批次计数均为 1000000。总耗时依次为 143998994、115125778、115242447 ns，中位数约 0.115 µs/对。本结果只计聚合与局部对象初始化，未测时钟读取、系统调用或受负载时的成本。现有证据不支持通过删除这两项聚合解决 rk534 的 232 µs 调度等待。

## 失败报文的窗口归属

当前 MediaRealtimeTransportTimingPlanner 以部署最大驻留时间生成 senderTransportLead。经 MediaRealtimeOutputPolicyPlanner 和 MediaTsDatagramEmissionPlan 传递，本规格整个媒体 AU 的 emit 到 dispatch 是 100 ms。rk534 报文 120914 的 release 到 deadline 为 33.330586 ms。MediaDatagramWireDeadlinePlan 取协议完成上限与 max(release, materialized)+100 ms 中较早者，因此该报的约束来自协议完成上限。33.330586 ms 并非部署配置值。

现存记录未保留该报的完整 publication_role、原始协议期限和前缀上限，无法把两者相差的 66.669414 ms 归因于编码、排队或维护包。下一轮保留同一序号 reservation_failed 原行，包括 planning_cursor、planning_publication、planning_protocol_begin/end，并关联同一 cursor 的前一前缀提交。publication_role=media 仍可能承载 PCR/PSI。先用 mux publication 事件核实该 cursor 和 publication 属于视频 AU；维护组另用其 due/deadline。对已核实的视频 AU，以原始期限 O、前缀上限 L、实际 release R 计算协议时间线推进 R−(O−100 ms) 和维护约束收紧 O−L；再以 planning_observed、planning_projected_available、mux_publication_ready 和 materialized 核算实际等待。leading_report 应按 publication 关联其受保护媒体。该复核使用既有诊断字段，无需新增公共参数。
