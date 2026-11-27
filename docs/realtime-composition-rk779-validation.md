# RK779 四源 RTP 至 H.264 3840×2160p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 双轮独立 CLI

生产提交 788342e0。执行 bash acceptance/rk779/run.sh，原规格四路 FFmpeg、实际 realtime CLI 与 VLC 参数沿用 [RK769](realtime-composition-rk769-validation.md)，运行标识 rk779，输出 --rtp-port 42820，VLC 接收 rtp://@:42820，RC 42822，均属 PID 26460。首轮目标源 2072441/2072442、CLI 2072443、监控 2072445/2072446、本机源 31072/25524；第二轮目标源 2083383/2083384、本机 19068/32908。八个源自然退出 0。第二次全失源后 CLI 继续运行，核对 exe 后 TERM 请求停止并退出 0。VLC 通过 RC stop、quit 结束。

目标机执行 tcpdump -i eth0 -s 96 -w acceptance/rk779/audio.pcap 'udp dst port 61022'，PID 2070218。两个 SSRC 各 5229 个连续 PT 97 包，内核丢包 0；相邻包最大间隔分别为 72.807 和 66.345 ms。按各 SSRC 首包归零后，以实际到达时间减 44100 Hz RTP 时间，范围分别为 −0.675 至 0 秒和 −0.666 至 0 秒。

使用 [RK777](realtime-composition-rk777-validation.md) 相同的离线 ffmpeg silencedetect 命令，输入替换为 composition-rk779-received.ts。ffprobe 确认 H.264 3840×2160 与 44100 Hz 双声道 AAC。275.033 秒录制中，仅在两次停源期间检出超过一秒的静音，区间为 119.675374–147.882018 秒与 265.618957 秒至录制结束。VLC 原生快照第 601 帧四格灰度标准差为 27.1/27.1/30.9/24.8，第 3901 帧全黑，第 5101 帧恢复为 15.7/15.7/49.5/14.5，第 8101 帧再次全黑。

运行期间的原始漂移相位采样值包括 9070 ns 和 11338 ns；最终 workerErrors=0、droppedBuffers=0，进程平均整机 CPU 19.269829%，峰值工作集 71118848 字节。聚合提交 11858 帧、10472301 个真实样本和 1670291 个静音样本，3 个候选过期，最大过期距离 30552 样本。独立 realtime CLI 本轮双轮音画与失源重入通过。同版 RK777 仍有一次活动期异常静音，RK779 未复现，原因尚未证实。与 [RK778 C 示例](realtime-composition-rk778-validation.md) 的共同通过项用于后续 Windows 同规格验证。
