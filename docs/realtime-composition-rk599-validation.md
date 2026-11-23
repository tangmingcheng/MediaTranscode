# RKMPP 四源 H.264/HEVC RTP 转 720p30 H.264 VBR 8–12 Mbps 与 AAC 192 kbps MPEG-TS/RTP

采用 462e4fab 全核心增量构建。首轮 CLI、FFmpeg、VLC 与监控命令复用 [rk593](realtime-composition-rk593-validation.md)，标识替换为 rk599。重入在原 CLI 上执行 bash reentry.sh，与首轮相同的四条 FFmpeg 命令重新推送完整 120 秒源，输出日志名替换为 reentry0 至 reentry3。目标 runner 254225，首轮源 254227/254228，CLI 254229，监控 254231；Windows 源 6288/23676，VLC 33720。四个首轮源全部自然退出 0。重入 runner 265213，目标源 265214/265215，Windows 源 36420/35752。

首次启动产生四份 generation=1 release，每份均包含 16 个视频候选，源 2 另有 221 个音频候选。VLC 原生 1280×720 第 301 帧快照四格灰度标准差为 20.31、20.32、24.24、19.41；第 3601、3901、4201、4501 帧均为四格零标准差。首轮后同一 CLI 维持输出并接收重入。rk598 的传输授权错误未再出现。平均整机口径进程 CPU 19.842546%，峰值工作集 81797120 字节，encodedPacketsPushed=46230，最后记录的 filtered_phase_ns=20409。

重入 CLI 自然退出 1。视频 AU 4133（222375 字节）的 adapted_created 至 write_entered 为 58.925894 ms；相同 generation=1、stream=video、canonical_sequence=4133 的 current_au_failure 摘要为 published=1、completed=1、samples=1、would_block=3、incomplete=0。发布至协议提交 30.925080 ms，提交至复用器恢复 1.547323 ms。前一视频 AU 4132 三个前缀均完成，发布至提交累计 75.844943 ms。首错为 TS accepted-work admission check exceeds original deadline，pending_media 路径 observed_now_ns=projected_available_ns=144492985337，deadline_ns=144510683246。余下 115432 字节/88 个报文；媒体服务 19.032320 ms，RTCP 预留 0.015360 ms，实际剩余 17.697909 ms，总计差 1.349771 ms。该次采样未分解内核调度和发送调用占用。

离线执行 ffmpeg -hide_banner -nostdin -i out/acceptance/composition-rk599-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL，录制长 137.37 秒，117.465488–137.374376 秒静音直到末尾；未验证重入有声或四格恢复。按上述精确 PID 清理重入源，目标重入源清理退出 255；VLC 经 RC 42120 quit 关闭。
