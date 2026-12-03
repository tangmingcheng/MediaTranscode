# 单源 RTP 音视频的代际排空

WIN823 在停源时已向 AAC 编码器提交、尚无对应输出的尾部为 2048 个采样。WIN834 的独立单源在第二轮停源后仍以无进展超时退出。队列为空、源进程退出和收到第一个 BYE 都不足以证明编码器或网络已排空。[WIN823 尾部对照](realtime-single-av-win823-validation.md)

WIN835 对两个输入代逐包还原尾帧：每代末个 VCL 均与原片逐字节相同。输出两代均在各自最后一个视频 AU 严格解码失败，从对应 TS 段仅去掉该 AU 后，两段严格解码均成功。撤销时两代各有 19 和 24 个已物化但未提交的数据报。RK836 第一代最后一个编码 AU 为 68498 字节，线上只收到 47642 字节。Windows 的代首随机访问问题已在 WIN838 通过前两代首 AU 独立解码验证。[WIN835 分代对照](realtime-single-av-win835-clock.md)

## 结束语义与接线

1. RTCP BYE 仅作用于报文列出的 SSRC。分别核对视频和音频成员，复用 prepared source 的已接收水位、乱序等待截止和 EndGeneration。单源当前的 RawRtpInputNode::processRtcp 使用 InvalidateMember；切换前须由 planner 建立 SharedSourceOutput 的完整排空契约。GStreamer 同样独立通知成员离开。[GStreamer rtpbin](https://gstreamer.freedesktop.org/documentation/rtpmanager/rtpbin.html#rtpbin::on-bye-ssrc)
2. 同代的 EndGeneration 必须排在已接受数据之后。解码器和重采样器已有相应处理。编码器需排完已接受的帧，提交空帧并接收至 AVERROR_EOF，发送全部尾包后才可向下游传递代末事件。视频编码器根据能力复用或重开，音频编码器重开。EOF 才结束节点；Flush 仍按其现有语义处理。[FFmpeg 编解码 API](https://ffmpeg.org/doxygen/trunk/group__lavc__encdec.html)
3. 调度器在两轨都结束时合并代末标记（75f9c6b4），TS 访问单元适配器按代传递（0d1d9c7d）。封装器停止生成本代维护包，数据报节点按 FIFO 发布标记。发送端核对队列、取消计数和提交水位后，在同一次仲裁内确认两轨并换代（2799bd01）。该段已通过双人源码审查，真实单源输入尚待接入。
4. 关闭旧代期间如果收到新 SSRC，保留现有有界准备存储和超时约束。调用方停止与输入成员离开分别处理。ProgressTimeout 保留失败退出及首错；不能仅凭停源后超时将结果改为成功。

## 视频编码器的代末能力

两端已打开的 FFmpeg 库对同一能力给出不同结果。Windows 的 h264_nvenc 和 hevc_nvenc 均报告 capabilities=0x340022，包含 AV_CODEC_CAP_ENCODER_FLUSH。RK836 使用的 h264_rkmpp 和 hevc_rkmpp 均报告 0x40020，该位为零。RKMPP 运行日志也报告忽略 flush。编码节点需在本代送空帧、取完所有延迟包后，根据 planner 记录的实例能力，在下一代复用或重开。重开需沿用原 resolver 的选项、硬件设备与已核算的帧池预算，核对新实例参数，在解除旧实例所有权后再绑定新实例。不能把一次 flush 调用成功返回当作已重置的证明。[FFmpeg flush API](https://ffmpeg.org/doxygen/trunk/group__lavc__misc.html)

音频编码节点修改见 aed3ac3a。已接受媒体的代先排空 FIFO 和编码器再发布结束标记；空代验证账本后直接传递标记。两位独立审查者均通过该节点的源码审查。上下游代末接线及末包到达接收端仍待验证。

提交 6e114966 已把复位方式绑定到编码器实际能力；提交 9f33f635 提供已锁定成员身份及捕获水位。Windows 开发中间态一次全量构建在两个 CLI 链接阶段失败，未保留具体链接器错误码。随后全目标 Release 重建退出 0，realtime CLI 为 7839744 字节，SHA-256 为 CF81B4FECAB6E9E725C46447A2A9E21B2BADE96BFA901F6BDAED7F1B3D53C080。该产物用于双代诊断；构建时间早于最终输入边界修正。

WIN839 首次将旧代结束标记送到启动协调器，节点 13 拒绝共享域，CLI 退出 1；输出 RTP 序号虽连续，线端末段 H.264 严格解码失败。共享域代末改用已发布的输出许可和封口成员校验（1e2fd5d7）。WIN840 诊断产物已完成 Windows Release 全目标重建，SHA-256 为 919DB60126173F877F085D498D272B2A531C09187395BD902B78CBEAA3B06DB3。[WIN839 逐包及退出记录](realtime-single-av-win839-generation-boundary.md)

WIN840 已通过启动协调器，第一代视频编码器收到 EOF 并完成排空；首个错误移至节点 33，输出路由拒绝代末控制。9cb5c9f5 修复串行音视频路由的代末转发，13566891 修复 RTP 旧源过滤、继任源有界回放和错误 PT 的处理顺序，两项均通过双人源码复审。WIN841 的 Release 产物包含路由修复，编译时尚未包含最终 PT 修改，其结果只用于定位。[WIN840 实际命令与失败记录](realtime-single-av-win840-generation-router.md)

退出判定见 MediaRealtimeVideoRunController：线程运行时报告 threadedCompleted() 才产生 SourceCompleted；已配置输出且输入活动和输出进展同时超过 progressTimeout 时产生失败 ProgressTimeout；调用方请求停止产生 CallerStop。单源 RTP 在 EndGeneration 后继续等待重入，测试须分别记录每代媒体是否送达和最终会话退出原因。

## 真实链路门禁

同一 120 秒输入依次执行单轮停源及双轮重入。按代核对线端接收、解码、编码提交、产包和发送的尾部区间，比较严格解码的最后音频包和最后视频帧。记录调用方停止和无进展超时的独立退出原因。纯视频、音视频和合屏连续输出共用节点，复验须覆盖双平台及四源全失源后继续输出。
