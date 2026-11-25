# RK656 四源 H.264/HEVC 转 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP

6c3165b1 目标机 Release 增量构建 355/355 退出 0。沿用 [RK655](realtime-composition-rk655-validation.md) 的四个 FFmpeg 源、realtime CLI 和 VLC 命令，编号改为 rk656；目标执行 setsid nohup bash run.sh </dev/null >runner.log 2>&1。50 Mbps 出口，100 ms 最大驻留。启动器 971363、目标源 971366/971367、CLI 971368、监控 971370、Windows 源 6804/29980、VLC 19520。

生产图完成预检。关联画布记录 black_count=0、tile_count=4、batch_completion_total_ns=3091742，证明本次四格构帧使用了免清底分支。首个视频 AU 的媒体 release=6342574503 ns，调度器在 release 前 31.885062 ms 已看到视频首项，在 release 后 4.180868 ms 看到音频首项；复用输入就绪晚 16.467337 ms，85 报前缀产生晚 20.997615 ms。该前缀发布至协议提交 27.143752 ms，提交到复用恢复 0.269215 ms。检查时当前时刻与预计可发送时刻同为 6390978960 ns，余 51.595543 ms。尾部 335580 字节、255 报需媒体服务 55.324800 ms，RTCP 余量 0.015360 ms。即使移除全部 RTCP 余量，仍缺 3.729257 ms。

CLI 自行退出 1，节点 96 报 pending_media 准入超期 3.744617 ms，workerErrors=1。短运行平均整机 CPU 51.528895%，峰值工作集 77803520 B，末次 filtered_phase_ns=9071。目标两源清理退出 255。VLC 接收录制 0 字节，无快照或音频内容证据。本轮关闭 RK655 的契约预检回归；4K 发送期限、失源重入及跨平台画面验证仍待完成。
