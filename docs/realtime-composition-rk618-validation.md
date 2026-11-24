# rk618 解包 CLI 四源 H.264/HEVC RTP 至 H.264 1280×720p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP

沿用 [rk617 双机源、VLC 和监控命令](realtime-composition-rk617-validation.md)，运行号为 rk618。目标执行 bash run.sh、bash reentry.sh，CLI 替换为 env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT /home/tang/MediaTranscode-composition-09093919/out/delivery/unpacked-e39935b9-20261124/media-transcode-rkmpp-e39935b9-20261124-portable/bin/media_transcode_realtime_video_cli。活动阶段 /proc/2861100/exe 与 maps 确认该程序和 libavcodec.so.62、librockchip_mpp.so.1、librga.so.2 均来自同一解包目录。

首轮目标 runner 2861096、源 2861098/2861099、CLI 2861100、监控 2861102，Windows 源 36756/13916、VLC 7232。四源自然退出 0，VLC 第 301 帧四格标准差 16.40/16.40/23.87/16.36，第 4201 帧全黑。重入 runner 2873616，目标源 2873617/2873618，Windows 源 11176/30496。CLI 自然退出 1。重入源按 PID 清理后退出 255/255/-1/-1，VLC 经 RC 42120 quit。按 rk617 同一 FFmpeg silencedetect 命令检测接收录制，119.666190 秒至末尾 154.107551 秒静音；未证实重入恢复。平均整机 CPU 17.899621%，峰值工作集 79433728 字节，workerErrors=1，首代末次滤后相位 11338 ns。

节点 96 的 pending_media 拒绝视频 AU 4633。可开始服务时间 163051648476 ns，期限 163063921265 ns，窗口 12.272789 ms；88 个媒体报文需 19.032320 ms，不含 RTCP 已差 6.759531 ms。适配完成至进入复用器等待 54.724020 ms，上一视频 AU 4632 三个前缀发布至协议提交合计 70.719853 ms，提交后至复用恢复合计 0.200669 ms。与构建树 rk613 同类首错。解包 CLI 门禁失败，维持候选包状态。
