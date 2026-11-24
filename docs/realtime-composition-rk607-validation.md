# rk607 四源 H.264/HEVC RTP 转 720p30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP 普通重编码线程对照

使用 [rk593](realtime-composition-rk593-validation.md) 四源 FFmpeg、VLC、独立 CLI、监控和重入命令，标识替换为 rk607。目标机执行 bash run.sh、bash reentry.sh。CLI 命令单独前置 `LD_LIBRARY_PATH="${LD_LIBRARY_PATH/ffmpeg-retry\/libavcodec/ffmpeg-retry-owner\/libavcodec}"`。/proc/533063/maps 确认 CLI 加载 ffmpeg-retry-owner/libavcodec/libavcodec.so.62，SHA-256 为 561eeac980657421bb25d8a05430a0a1d2e16b36e76d50cac76d08aa9995b3ec；源 PID 533061 仍加载 ffmpeg-retry/libavcodec/libavcodec.so.62，对应 ab73c4c3719c26817bbe8818fa56f414354af707b26e6c104f2bb3c85434b3e7。没有修改已安装的库。候选在显式启用超帧重试时使用 MPP_TIMEOUT_BLOCK，改变输入任务归还处理；其实际重编码执行及取消限制见 [rk549 后续核验](realtime-composition-rk549-validation.md)。

runner 533059，目标源 533061/533062、CLI 533063、监控 533065；Windows 源 30204/38964、VLC 38860。VLC 快照 00901 四格灰度标准差为 23.08、23.07、27.29、29.84。四路首轮源自然退出 0，03601 全幅亮度 [0,0]。同一 CLI 重入 runner 544890，源 544891/544892/13112/39128。

编码器读回 I/P 阈值 800000 bit、retries=1，未启用拆包与丢帧。重入待发送视频 AU 4576 的实际编码包为 277625 字节，前一视频 AU 4575 为 43 字节。该轮未观测每帧实际重试次数。此包从 ready_master_ns=155306894539 至 deadline_ns=155416051651 有 109.157112 ms。CLI 自然退出 1，发送器拒绝序号 121978，最早时刻 155415891615 ns 超过最迟时刻 155415834691 ns，差 56.924 µs。当前批次序号 121934–121979，已有 44 报提交，服务 9.546240 ms、起发迟到 2.529672 ms、提交区间 1.903720 ms。前一个视频包很小也能复现超期；重入失败不以连续两个大视频包为必要条件。切换已有普通线程候选无法保证原规格链路通过。

平均整机口径 CPU 18.677356%，峰值工作集 57004032 字节，encodedPacketsPushed=51182，末次 filtered_phase_ns=13605。以 rk602 相同 silencedetect 命令读取录制，113.872336–146.485828 秒静音至尾，未观察到所选音频恢复。按 PID 清理重入源，目标源退出 255，VLC 经 RC 42120 quit。该库仅在本次 CLI 进程内选用；未打包。

## 失败报文的可用窗口

AU 4576 的 ready_master_ns=155306894539，emit_master_ns=155316051651，原始截止为 155416051651 ns。报文 121978 的预约错误中 release_ns=155349388035。它的协议释放比 AU 就绪晚 42.493496 ms、比 AU 的 emit 晚 33.336384 ms；从该报文释放到截止实际只有 66.663616 ms。这个释放时刻只属于该报文所在前缀。不能把整帧从 ready 到 deadline 的 109.157112 ms 全部分配给它，也不能把前 42.493496 ms 全部当成线程空闲。

预约错误中的 now_ns=155415686030，距截止尚有 365.621 µs，本报文服务需 216.960 µs；如果仅看当前采样时刻，仍有 148.661 µs 余量。但已提交序号 121977 的完成时刻为 155415674655 ns，加上一报服务 216960 ns 得到理论最早起发 155415891615 ns，比 now 晚 205.585 µs。扣除余量后正好超出 56.924 µs。失败时的约束来自前一报已消耗的服务与间距。即使把采样提前，前一报的实际提交完成时刻仍约束下一报。

MediaTsPendingEmission 将前缀 release 与 schedule.prepareAccessUnit 返回的 deadline 逐次核对，MediaTsPrefixPublicationPlanner 使用 max(prefixRelease, publishedWork.availableAt) 计算预计起点，并把原 prefixRelease 放入发布窗口。提前发布描述符本身无法提前这个起发下界。该分析使用同轮保存的错误时间戳，未改发送策略。

进一步核对 MediaTsDatagramEmissionSchedule::accessUnitReservation，媒体预约的 notBefore 与 reservationCompletion 都取 active.timelineAvailableAt。纯媒体前缀提交更新累计字节，但此处不会再按这些字节为下一前缀增加一次串行服务时长。维护组完成时则可把自身 timelineAvailableAt 交回当前 AU。本轮未留存该 AU 各次维护组的前后时间，不能把 33.336384 ms 全部归于某一次 PCR/PSI 维护。

### 协议释放时刻的来源

在当前 MediaTsDatagramEmissionSchedule 中，全局可用时刻初始化为 origin。打开一个 AU 时取 max(本帧 emitOnMaster, 之前的全局可用时刻)；插入一组维护包时取 max(该组计划时刻, 当前父级可用时刻)。普通媒体和维护包在各自组内提交时沿用该时刻，完成组后将它交还父级。MediaRtpWireDatagramMaterializer 生成媒体 RTP 条目时沿用输入的 canonicalRelease。因此，按当前实现追查失败报文 155349388035 ns 的来源，应核对这一代先前 AU 的 emitOnMaster 和维护组的计划时刻，包含进入当前 AU 时已继承的全局值。逐包实际提交耗时可以推迟物理发送，但不会直接累加到这个协议释放字段。缺少匹配记录时不能判为特定维护包导致。

planBatch 先用一个报文检查维护是否已到期或是否还能满足维护的最迟起发时间，再按可用字节、最大批量和剩余服务时间二分选择可容纳的最大连续前缀。durationForPayload 的第二个参数 1 表示一次物化批次；媒体报文数由有效载荷长度计算。本次源码核对未发现它把整个前缀按单个媒体报文计费。
