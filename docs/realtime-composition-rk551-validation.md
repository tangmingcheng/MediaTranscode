# rk551 四源出口主动等待对照

本轮使用 rk547 的 FFmpeg 非阻塞依赖、普通 Linux 调度及相同 50 Mbps / 100 ms 限制。目标机临时更改 MediaScheduledDatagramSenderNode::waitUntil：若剩余时间不超过本包已规划的服务时长，就继续检查会话时钟；其余仍用原有可中断等待。诊断 CLI SHA-256 为 5fccc14dd626719ab4aca1d60be06e1be074ce82e9ee383150ba404c643cc3ca。测试结束已恢复目标源码并增量重建，CLI 哈希与原始备份均为 1b9456e39524c741a327aa67bb450ddf4fd18690701988bac46f204e4e28a5db。

实际 CLI、FFmpeg 与 VLC 命令沿用 [rk531](realtime-composition-rk531-validation.md) 的两段 Bash 和五条 PowerShell，运行号替换为 rk551，仅给 CLI 增加 rk547 的 LD_LIBRARY_PATH。分别执行 nohup bash acceptance/rk551/run.sh >acceptance/rk551/runner.log 2>&1 & 及 nohup bash acceptance/rk551/reentry.sh >acceptance/rk551/reentry-runner.log 2>&1 &。三路 H.264、一路 HEVC RTP 转 1280×720、30 fps H.264 VBR 8–12 Mbps，选定源 2 的 AAC 转 192 kbps AAC，输出 MPEG-TS/RTP。首轮 PID 2878261、2878262、29992、33912，重入 PID 2895861、2895862、37204、9084。八次发送均自然退出 0。整个测试使用 CLI 2878263、监控 2878265、VLC 39252。第二段全失源后 CLI 仍运行，测试结束经 SIGTERM 受控退出 0。

VLC 快照 01201、03901、04801 分别为四格、全黑、重入后四格。对 VLC 录制执行 ffmpeg -hide_banner -nostdin -i out/acceptance/composition-rk551-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL。第一次断流静音为 118.975692–143.821315 秒。第二段恢复有声，261.484830 秒后再次静音至录制终点 276.801678 秒。第二代 av_drift_trace 在源时间约 211 秒处记录 filtered_phase_ns=11338、filtered_frequency_ppm=0。工作线程 102 累计 CPU 时间 59.636431 秒，进程墙钟约 283 秒；首段结束时对该线程的 ps 采样为 23.5%。进程累计平均 CPU 最高 164%，RSS 峰值 70472 KiB，丢弃缓冲 0，427982 次预约全部释放。

此轮对照确认该等待方式可以完成真实重入。一个报文的服务时长只限制单包等待，连续待发报文可以占满一核。诊断分支直接 continue 还会绕过原 wait() 对 Interrupted 的检查。因此不能直接作为默认库实现；正式方案需要可中断、跨包累计的 CPU 时间预算及明确的部署选择。本轮没有生成发布包。
