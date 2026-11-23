# rk569 解包 RKMPP 独立 CLI 四源重入等待定位

复用 [rk568 四源 H.264/HEVC RTP 转 720p30 H.264 VBR 8–12 Mbps 与 AAC 192 kbps TS/RTP 命令](realtime-composition-rk568-portable-cli-validation.md)，标识换为 rk569。VLC 28780；首轮源 3670421/3670422/35756/27488 均自然退出 0；CLI 3670423，监控 3670425，发送线程 mt-n102 TID 3670737。重入源 3690180/3690181/1364/5788。CLI 自然退出 1 后按 PID 终止重入源，目标源退出 255；VLC 经 RC 42120 quit 关闭。ffmpeg -hide_banner -nostdin -i out/acceptance/composition-rk569-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL：静音 119.631655–149.137959 秒直至结束，未证实音频恢复。第一代末次滤后相位 9071 ns。workerErrors=1，整机平均 CPU 17.631908%，峰值工作集 63741952 字节。

创建 /sys/kernel/tracing/instances/mt-rk569 并设 trace_clock=mono。hrtimer_start 按 common_pid 过滤发送线程，hist 触发器返回无效参数，改从该实例 trace_pipe_raw 中按事件类型与发送 TID 识别其定时器，hrtimer_expire_entry 按该地址过滤。sched_wakeup 限定目标 TID；sched_switch 限定切入或切出此 TID。cat trace_pipe 的 PID 为 3681700，追踪前先确认确有匹配的到期事件。结束时关闭追踪、终止读取进程、核对八核 overrun、commit overrun、dropped events 全为零，禁用事件并删除实例，随后确认实例不存在。

失败视频 AU 4486 的适配完成至进入复用器为 602105087342710–602105150879575 steady ns，历时 63.536865 ms。该窗口内按同一定时器地址配对设定、到期、发送线程被唤醒及重新上 CPU 四个事件，获得 142 个完整周期。相对设定到期时刻，至到期事件 now、再至 sched_wakeup、再至 sched_switch 切入，三段累计约 0.601366、4.678341、4.717000 ms。仅覆盖可配对周期；调度事件文本时间戳精度为微秒，定时器 expires 和 now 字段为纳秒。

最慢完整周期的期限为 602105120209681 ns，到期事件 now=602105120213515 ns（晚 3.834 µs）；602105.120235 唤醒发送线程，602105.121051 才切入 CPU 1。约 841 µs 总迟到中，约 816 µs 落在已被唤醒至获得 CPU。切换前一线程 mt-n23 是源 0 的 VideoDecode，与发送线程的记录优先级同为 120。仅采集了涉及发送线程的切换，不能将 816 µs 全部归给源 0，也不能套用到 rk568 的 2.494 ms 样本。

本轮首错为未发布 TS 尾部准入：223344 字节、170 个媒体报文；可用窗口 36.412847 ms，媒体服务 36.823040 ms，RTCP 预留 0.015360 ms。仅媒体就超出 0.410193 ms，包含预留共超出 0.425553 ms。此轮证明失败窗口内存在唤醒后排队，并排除 RTCP 预留作为拒绝的必要原因；尚未证明单一调度间隔导致整个 AU 超期。维持候选包状态。

## 准入起点的两种来源

AU 4486 的 ready_master_ns=153215694666，到 deadline_ns=153254251299 尚余 38.556633 ms。与尾部估算总服务 36.838400 ms 比较，若能立即开始尚有 1.718233 ms 余量。错误中的 available_ns=153217838452 比 ready 晚 2.143786 ms。available 是预计可开始服务的时刻，这段差值不能直接归给复用线程执行。共享代码在正常待发路径使用已接纳工作的预计可用时刻；周期维护路径还推演 PCR/PSI 的释放和服务。两条路径原先共用同一错误标签。新增 admission_path、observed_now_ns、projected_available_ns，可在后续故障中区分真实采样时刻、既有工作预计占用和维护推演。两位独立源码审查均通过。
