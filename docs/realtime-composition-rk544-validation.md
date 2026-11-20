# rk544 RKMPP 四源断流与重入

与 [rk531](realtime-composition-rk531-validation.md) 的两段目标机脚本、五条 Windows 媒体命令完全相同，仅将 rk531 换为 rk544。两段均使用原始 120 秒源。RKMPP realtime CLI 将 3 路 H.264、1 路 HEVC RTP 转为 1280×720、30 fps、H.264 VBR 目标 8 Mbps、上限 12 Mbps，所选输入 2 的 AAC 转 AAC 192 kbps，输出 MPEG-TS/RTP。出口仍为 50 Mbps、最长 100 ms。

执行 `nohup bash acceptance/rk544/run.sh >acceptance/rk544/runner.log 2>&1 &`。核对发送线程名称 mt-n102 后执行 `chrt -d -T 216960 -D 216960 -P 216960 -p 0 2478331`，由 `chrt -p 2478331` 两次回读 SCHED_DEADLINE 及三个参数。216960 ns 为 1356 字节按本轮出口速率的一包服务时长。此对照为线程预约一个 CPU 等效带宽，测试进程退出后释放。仅此一轮验证，未形成库启动或部署契约。目标内核 deadline 最小周期 100 µs。[Linux 调度说明](https://docs.kernel.org/scheduler/sched-deadline.html)

首轮四源 PID 2477971、2477972、29724、3004。断流后同一 CLI 2477973 保持运行，再执行 `nohup bash acceptance/rk544/reentry.sh >acceptance/rk544/reentry-runner.log 2>&1 &`。重入源 PID 2495726、2495727、4692、34308。两轮八次发送均自然退出 0。第二次全失源后 CLI 仍在出流，核对 exe 后发送 SIGTERM，CLI 受控退出 0，所有 425977 次存储预约均释放，丢弃缓冲计数 0，RSS 峰值 59372 KiB，ps 累计平均 CPU 最高 155%。VLC PID 30148 经 RC quit 退出。快照 01201 首轮四格可见、04201 全黑、05101 四格恢复。

对 VLC 录制执行 `ffmpeg -hide_banner -nostdin -i out/acceptance/composition-rk544-received.ts -map 0:a:0 -vn -af silencedetect=n=-60dB:d=1 -f null NUL`。录制 299.83 秒，AAC 44100 Hz 双声道。119.648027–154.918821 秒静音，之后恢复有声，272.599206 秒再次静音直至结束。独立音频包计数 12916、视频包 8997。内部 av_drift_trace 在两代各有 27 次观测，覆盖各自约 115.57 秒，filtered_phase_ns 分别稳定为 9071 和 11338，filtered_frequency_ppm、stretch_ppm、recovering 均为 0。

离线逐包检查 VLC 录制的 PTS：音轨第 45 至 46 包倒退 4058 个 90 kHz tick，视频第 30 至 31 包倒退 3148 tick；其后两轨均未再检测到倒退。音频离线匹配在周期性源中得到多组高相关峰，不能用来证明内容级毫秒对齐。需要区分启动时的生产输出和 VLC 重封装时序。结论：在上述发送线程调度条件下完成了两段四源真实运行、黑屏、静音、同会话画面及声音恢复。普通调度的 rk542 仍失败，库的可重复启动、接收端启动 PTS 原因和发布门禁尚待验证。
