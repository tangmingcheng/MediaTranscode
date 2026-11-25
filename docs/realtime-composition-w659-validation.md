# W659 Windows 四源 H.264/HEVC RTP 至 3840×2160p30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP

261d10e1 工作树 Release，包含既有未提交改动。按 [W657](realtime-composition-w657-validation.md) 的 Windows 全部 CLI、FFmpeg、VLC 命令执行，将 w657 替换为 w659。50 Mbps 出口，100 ms 驻留。首轮源 PID 37792/11436/20724/34168，重入源 17668/30576/38344/24220，均自然退出 0。CLI 6332 在二次失源后继续输出，独占控制台 Ctrl+C 退出 0。VLC 27160 通过 42120 RC quit 退出。

VLC 原生快照帧 301、4501 的四格亮度标准差分别为 15.54/16.96/21.65/14.82、17.75/15.27/22.52/19.01。3901 和 8101 帧各格亮度极值均为 0。按 [W614](realtime-composition-w614-validation.md) 的离线音频检查，静音区间 115.688413–146.983469 和 264.622222–293.500771 秒。FFprobe 得到 3840×2160 H.264 和 44100 Hz 双声道 AAC。VLC 录制 TS 探测 r_frame_rate=60/1；ffprobe -select_streams v:0 -show_entries packet=pts -of csv=p=0 得到 8807 个视频包，首末 PTS 为 36000 和 26447780，90 kHz 下实测平均 30.007 fps，最常见间距 3000 ticks。VLC 有显示迟到 81 ms 警告。workerErrors=0、deadline_misses=0，末次 filtered_phase_ns=13605，平均整机 CPU 2.181302%，峰值工作集 429342720 B。

D:/Wireshark/dumpcap.exe -i "\Device\NPF_Loopback" -f "udp and (dst port 42024 or dst port 42025)" -a duration:360 -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-w659.pcapng -q，PID 14296，自然退出 0。端口 42024/42025 各 230831/73 报，合计 287021724 IPv4 字节，报告丢弃 0，时间戳无逆序。按 [W633](realtime-composition-w633-validation.md) 以整纳秒扫描连续闭区间，最大超额 1356 B。该结果覆盖本次 Windows 回环出口；RKMPP 物理出口及 SDK 仍待独立验证。
