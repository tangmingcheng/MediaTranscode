# RK671 四源 4K30 首视频 AU 发送超期

84efdedd RKMPP Release，命令沿用 [RK670](realtime-composition-rk670-validation.md)，仅替换运行编号。四路 H.264/H.264/H.264+AAC/HEVC RTP 至 3840×2160p30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP；出口 50 Mbps、驻留 100 ms。启动命令 PID 1660661，目标源 1660664/1660665、CLI 1660666、监控 1660668；Windows 源 3892/34192、VLC 35536。

首个视频 AU 编码 423524 B，复用就绪比 emit 晚 8.169009 ms。发布 4 个前缀，完成 3 个；从发布至协议提交累计 69.803173 ms。第四个前缀关联活动发送批次 264–337，成功提交前 51 报。其服务需求累计 11.064960 ms、启动迟到累计 6.040936 ms、提交区间累计 1.662240 ms、服务间隙 0，计费完整。服务和额外开销合计 18.768136 ms。最长启动迟到为序号 290 的 1.196773 ms，同批等待目标最大迟到 1.193564 ms。节点 102 在序号 315 提交前失败；允许起始窗口 5601511793–5601519067 ns，仅 7.274 µs，实际检查 5601550338 ns，超过最晚时刻 31.271 µs。失败报未计入上述成功前缀。

build_video 最大 6.349111 ms（cursor 0），canvas 最大 6.120148 ms（cursor 0）。新观测 release_candidate 最大 0.170920 ms、validate_video_metadata 最大 0.132419 ms（均 cursor 2）。此轮没有复现 RK670 的 279.50 ms 构建停顿。CLI 自行退出 1，workerErrors=2，短程进程平均整机 CPU 39.603960%，峰值工作集 69443584 B，末次 filtered_phase_ns=1。VLC 经 RC quit，录制 0 字节，无音画或重入验收。

### 迟醒归因及 CPU 拓扑复核

目标机只读检查 /sys/devices/system/cpu/{online,isolated}、各 cpu_capacity 及 /proc/self/status：在线 0–7，isolated 为空，本次 SSH 进程允许 0–7；CPU 0–3 容量 414，4–5 为 1002，6–7 为 1024。该值是调度器相对容量，不能据此承诺发包期限。[RK569 内核跟踪](realtime-composition-rk569-timer-trace.md) 曾在独立样本中测到到期仅迟 3.834 µs，发送线程被唤醒后约 816 µs 才获得 CPU。[RK606](realtime-composition-rk606-validation.md) 已把发送线程限制在 6–7，仍遇到后帧等待前帧服务；该对照没有给发送线程独占 CPU。本次 51 报的 6.040936 ms 累计起发迟到包含限速目标到提交前采样之间的全部时间，跨轮不能直接分摊为调度时间。按连续服务跨度折算，这段成功前缀实际达到约 29.48 Mbps（50 × 11.064960 / 18.768136），仅适用于该样本，不可作为 planner 的部署能力输入。

Linux 的 TX_SCHED 与 TX_SOFTWARE 可分别观察入队前及驱动交付前的时刻；RK671 的失败报在系统调用前已经超期，因此仅增加出口时间戳不能分解该报的用户线程迟醒。媒体准备预算可按同步分支的实际延迟与缓冲能力协商；单次最差值和 CPU 容量均不足以推导全局固定上限。[Linux timestamping](https://www.kernel.org/doc/html/latest/networking/timestamping.html)；[GStreamer latency](https://gstreamer.freedesktop.org/documentation/additional/design/latency.html)。
