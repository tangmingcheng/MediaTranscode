# RK653 四源 H.264/HEVC 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP

ebec596c 在目标机 355 项增量 Release 构建完成，独立 CLI 及 beta 静态库均已链接。RGA adapter 源文件两端 SHA-256 为 bcf9e92ed8ab0f214060102528380ba9199039c2c6074732e5413942b06cccea。按 [RK593 的命令及脚本](realtime-composition-rk593-validation.md) 将编号改为 rk653、输出端口改为 42024、尺寸改为 3840×2160，执行 bash run.sh >runner.log 2>&1，100 ms、50 Mbps。runner 826224、目标两源 826226/826227、CLI 826228、监控 826230、Windows 源 28208/33116、VLC 36552。

两条 SSH 连接被 reset。重连后发现目标机正常运行，五个远端 PID 已退出，result.txt 未生成。journal 在 11:31:06 记录 SSH 会话关闭及内核回收 CLI 的 RGA 句柄，无法确认 CLI 退出原因或退出码。最后监控时 CLI 已运行 22 秒；最后一份运行报告 workerErrors=0，整机平均 CPU 23.553041%，峰值工作集 68169728 B。没有完整阶段计时或退出记录，不能判定已解决发送迟醒。

Windows VLC 接收录制 18103836 字节。ffprobe -v error -show_entries stream=codec_name,width,height,avg_frame_rate,duration -of compact 检出 H.264 3840×2160 30/1 时长 15.282622 秒、AAC 时长 15.304222 秒。VLC 原生快照第 301 帧四格亮度标准差 19.80/19.80/24.76/19.75，第 601 帧为 14.95/14.93/21.43/14.91。601 至 3001 的采样帧解码像素哈希相同，不计作后续视频持续推进。中断前取得生产 DMA-BUF 四格出画及 AAC 流证据，尚未验收完整 120 秒、失源、重入、音频内容与漂移。
