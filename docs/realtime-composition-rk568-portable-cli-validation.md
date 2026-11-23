# 解包 realtime CLI 四源 H.264/HEVC RTP 转 720p30 H.264 VBR 8–12 Mbps 与 AAC 192 kbps MPEG-TS/RTP

生产提交 55af0d2d。解包 CLI 的同会话重入未通过。实际命令沿用 [rk564](realtime-composition-rk564-validation.md)，标识改为 rk568，目标 run.sh 中 CLI 命令以 env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT 启动 out/delivery/unpacked-55af0d2d-20261123/media-transcode-rkmpp-55af0d2d-20261123-portable/bin/media_transcode_realtime_video_cli 的绝对路径。首轮四源 PID 3592105/3592106/5856/8464，均自然退出 0。CLI 3592107、监控 3592109、VLC 35108，核实 libavcodec.so.62、libavfilter.so.11、librockchip_mpp.so.1、librga.so.2 均映射自解包目录。源结束后原 CLI 仍存活，重入 PID 3603560/3603561/36504/37780。CLI 自然退出 1 后清理这四个重入源，目标源退出 255，VLC 经 42120 RC quit 停止。

VLC 快照 00301 四格有内容，03901 至 04501 全黑。录制时长 143.93 秒；ffmpeg -hide_banner -nostdin -i out/acceptance/composition-rk568-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL 检出 119.611156–143.925556 秒静音至结束。最后一条音频漂移观测为第一代序号 4978、滤后相位 11338 ns。未观察到第二代四格及声音恢复。

首错为发送器 Datagram GBRA reservation misses its immutable completion deadline。包 121419 最早开始 147236201495 ns，最晚开始 147236074028 ns，缺口 127467 ns。批次 121391–121448 已提交 28 包，计账完整，累计服务 6074880 ns、起发迟到 4317315 ns、提交 1409651 ns、服务间隔 0。27 次等待的目标迟到合计 3479945 ns，其中包 121405 请求等待 198876 ns，等待 API 起止为 600974203222732–600974205904361 steady ns，历时 2681629 ns，下一观测比目标晚 2494420 ns。等待迟到包含于起发迟到；无法仅凭该等待区间分开线程调度和内核定时器的贡献。与构建目录 rk558 为同一发送阶段失败。平均 CPU 为整机 19.028677%、单核当量 152.229417%，峰值工作集 58126336 字节，workerErrors=2、graphPayloadPressureFailures=4。归档完整性与解包 C 示例验收结果见 [rk567](realtime-composition-rk567-portable-validation.md)。

## 同一次等待的绝对期限

按交付版本 55af0d2d 核对 waitUntil 与 MediaNodeWakeup::wait。包 121405 的 sampled_steady_ns=600974203217774，api_before_steady_ns=600974203222732，二者夹住 waitEntered，间隔 4958 ns。源码向 wait_until 传入 waitEntered 加 198876 ns，故实际绝对期限位于 [600974203416650, 600974203421608] ns。API 返回采样为 600974205904361 ns，即比最晚可能的等待期限迟 2482753 ns。这个下界仅依赖同一线程的 steady_clock，独立于主时钟偏差。可排除从 sampled_steady 到 waitEntered 的这段用户态转换解释本包的毫秒级迟到。等待到期后的内核唤醒、调度与条件变量重新加锁之间仍无分项证据。
