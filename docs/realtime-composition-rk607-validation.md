# rk607 四源 H.264/HEVC RTP 转 720p30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP 普通重编码线程对照

使用 [rk593](realtime-composition-rk593-validation.md) 四源 FFmpeg、VLC、独立 CLI、监控和重入命令，标识替换为 rk607。目标机执行 bash run.sh、bash reentry.sh。CLI 命令单独前置 `LD_LIBRARY_PATH="${LD_LIBRARY_PATH/ffmpeg-retry\/libavcodec/ffmpeg-retry-owner\/libavcodec}"`。/proc/533063/maps 确认 CLI 加载 ffmpeg-retry-owner/libavcodec/libavcodec.so.62，SHA-256 为 561eeac980657421bb25d8a05430a0a1d2e16b36e76d50cac76d08aa9995b3ec；源 PID 533061 仍加载 ffmpeg-retry/libavcodec/libavcodec.so.62，对应 ab73c4c3719c26817bbe8818fa56f414354af707b26e6c104f2bb3c85434b3e7。没有修改已安装的库。候选在显式启用超帧重试时使用 MPP_TIMEOUT_BLOCK，改变输入任务归还处理；其实际重编码执行及取消限制见 [rk549 后续核验](realtime-composition-rk549-validation.md)。

runner 533059，目标源 533061/533062、CLI 533063、监控 533065；Windows 源 30204/38964、VLC 38860。VLC 快照 00901 四格灰度标准差为 23.08、23.07、27.29、29.84。四路首轮源自然退出 0，03601 全幅亮度 [0,0]。同一 CLI 重入 runner 544890，源 544891/544892/13112/39128。

编码器读回 I/P 阈值 800000 bit、retries=1，未启用拆包与丢帧。重入待发送视频 AU 4576 的实际编码包为 277625 字节，前一视频 AU 4575 为 43 字节。该轮未观测每帧实际重试次数。此包从 ready_master_ns=155306894539 至 deadline_ns=155416051651 有 109.157112 ms。CLI 自然退出 1，发送器拒绝序号 121978，最早时刻 155415891615 ns 超过最迟时刻 155415834691 ns，差 56.924 µs。当前批次序号 121934–121979，已有 44 报提交，服务 9.546240 ms、起发迟到 2.529672 ms、提交区间 1.903720 ms。前一个视频包很小也能复现超期；重入失败不以连续两个大视频包为必要条件。切换已有普通线程候选无法保证原规格链路通过。

平均整机口径 CPU 18.677356%，峰值工作集 57004032 字节，encodedPacketsPushed=51182，末次 filtered_phase_ns=13605。以 rk602 相同 silencedetect 命令读取录制，113.872336–146.485828 秒静音至尾，未观察到所选音频恢复。按 PID 清理重入源，目标源退出 255，VLC 经 RC 42120 quit。该库仅在本次 CLI 进程内选用；未打包。
