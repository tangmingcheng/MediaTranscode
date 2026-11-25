# RK672 调度事件采集能力核验

目标机为 aarch64，perf_event_paranoid=2，本次在既有 root SSH 会话中执行 python3。通过 perf_event_open 打开 disabled 状态的 sched_switch、sched_wakeup、hrtimer_start、hrtimer_expire_entry 四种 tracepoint，每种成功后关闭 fd。无须安装 perf，也无须创建 tracefs instance。

再以独立短命 Python 进程验证读取。仅该探测进程用 sched_setaffinity 约束在其允许集的第一个 CPU。在该 CPU 建立 sched_switch 的 PERF_TYPE_TRACEPOINT fd，sample_period=1、sample_type=TID|TIME|RAW、use_clockid=1、clockid=CLOCK_MONOTONIC。PERF_EVENT_IOC_SET_FILTER 限定 prev_pid 或 next_pid 为该进程 TID。以 1 个元数据页和 8 个数据页 mmap，在 enable 和 disable 间 sleep 20 ms。实际 ring head=192、tail=0，读出两个 PERF_RECORD_SAMPLE（原始载荷各 68 字节），时间戳 790077180058766 与 790077200116445 ns，相隔 20.057679 ms。采样任务退出且 fd 和映射已关闭。

该结果验证本机内核接口、按线程事件字段过滤及单调时钟采样。样本来自能力探测进程。四源 CLI 的实际发送线程需要跨允许 CPU 采集；sched_switch 用 prev_pid/next_pid，sched_wakeup 用被唤醒的 pid。定时器到期事件须以线程实际启动的 hrtimer 身份配对，并核对事件缺失及跨 CPU 时间顺序。无法配对时应报告缺失。该路径仅使用进程私有事件 fd，原先为创建项目外 mt-rk672 实例请求的授权不再是跟踪的前置条件。
