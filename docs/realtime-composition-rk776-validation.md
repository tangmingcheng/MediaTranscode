# RK776 四源 RTP 至 H.264 3840×2160p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 的节点采样

静态库 fc18d92d，C 示例、四源 FFmpeg 和 VLC 的参数沿用 [RK774](realtime-composition-rk774-validation.md)。执行 ./sample 192.168.130.229 192.168.96.122 42808，VLC RTP 42808、RC 42810、PID 11796。临时 C 示例在 snapshot 首次报告 encoded_packets_pushed 后仅调用一次诊断桥：读取 mediaGraphDiagnosticGlobalConfig，设置 level=Flow、packetSampleInterval=250，再调用 mediaGraphDiagnosticSetGlobalConfig。未修改库。本机源 18800/38216，目标源 1948340/1948341、示例 1948342、监控 1948344/1948346。四源均自然退出 0，示例全失源后继续运行，核实 exe 后 TERM 请求停止并退出 0。

选中源的压缩 AAC 从节点 57（LockedPacketGate）发往节点 59（CanonicalInput）的通道 71，在 16:22:35.894 的 emit seq=250 时积压 88 项，16:23:16.53 的 seq=2000 时积压 618 项，16:23:28.136 的 seq=2500 时积压 771 项，末次统计的历史峰值为 845。节点 59 发往共享协调器 60 的通道 75 多次出现 pending_emit，16:23:14.26 的第 1250 次采样事件队列满 1/1。同期节点 60 向 binder 62 的单槽通道 76 也发生延迟发布。16:23:53.431–.433 的采样点包括节点 71/72 的取包和协调器的音频取包；不同端口的 seq 为独立计数，不作为同包延时。已证实协调器上游压缩音频实际排队；单次采样不足以证明每次等待均由视频触发。

最终 state=4、completion=2、worker_errors=0、RSS 73289728 字节、平均整机 CPU 15.339%、同尺寸 DMA32 峰值 108，原始漂移相位 11338 ns。4983 个音频候选过期，最长落后 1539667 个采样点。VLC 录制按 RK774 的 silencedetect 方法在 4.049909 秒至 167.481973 秒持续静音。本轮单轮诊断未通过活动音频门禁。
