# RK671 四源 4K30 首视频 AU 发送超期

84efdedd RKMPP Release，命令沿用 [RK670](realtime-composition-rk670-validation.md)，仅替换运行编号。四路 H.264/H.264/H.264+AAC/HEVC RTP 至 3840×2160p30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP；出口 50 Mbps、驻留 100 ms。启动命令 PID 1660661，目标源 1660664/1660665、CLI 1660666、监控 1660668；Windows 源 3892/34192、VLC 35536。

首个视频 AU 编码 423524 B，复用就绪比 emit 晚 8.169009 ms。发布 4 个前缀，完成 3 个；从发布至协议提交累计 69.803173 ms。第四个前缀关联活动发送批次 264–337，成功提交前 51 报。其服务需求累计 11.064960 ms、启动迟到累计 6.040936 ms、提交区间累计 1.662240 ms、服务间隙 0，计费完整。服务和额外开销合计 18.768136 ms。最长启动迟到为序号 290 的 1.196773 ms，同批等待目标最大迟到 1.193564 ms。节点 102 在序号 315 提交前失败；允许起始窗口 5601511793–5601519067 ns，仅 7.274 µs，实际检查 5601550338 ns，超过最晚时刻 31.271 µs。失败报未计入上述成功前缀。

build_video 最大 6.349111 ms（cursor 0），canvas 最大 6.120148 ms（cursor 0）。新观测 release_candidate 最大 0.170920 ms、validate_video_metadata 最大 0.132419 ms（均 cursor 2）。此轮没有复现 RK670 的 279.50 ms 构建停顿。CLI 自行退出 1，workerErrors=2，短程进程平均整机 CPU 39.603960%，峰值工作集 69443584 B，末次 filtered_phase_ns=1。VLC 经 RC quit，录制 0 字节，无音画或重入验收。
