# 单源 RTP 音视频的代际排空

WIN823 在停源时已向 AAC 编码器提交、尚无对应输出的尾部为 2048 个采样。WIN834 的独立单源在第二轮停源后仍以无进展超时退出。队列为空、源进程退出和收到第一个 BYE 都不足以证明编码器或网络已排空。[WIN823 尾部对照](realtime-single-av-win823-validation.md)

WIN835 对两个输入代逐包还原尾帧：每代末个 VCL 均与原片逐字节相同。输出两代均在各自最后一个视频 AU 严格解码失败，从对应 TS 段仅去掉该 AU 后，两段严格解码均成功。撤销时两代各有 19 和 24 个已物化但未提交的数据报。下一步在同一代关联编码器原始末 AU 和已发 PES 载荷，用字节对照确定截断位置。新代首两幅不含参数集或 IDR，需另行核对重新入流的随机访问边界。[WIN835 分代对照](realtime-single-av-win835-clock.md)

## 结束语义与接线

1. RTCP BYE 仅作用于报文列出的 SSRC。分别核对视频和音频成员，复用 prepared source 的已接收水位、乱序等待截止和 EndGeneration。单源当前的 RawRtpInputNode::processRtcp 使用 InvalidateMember；切换前须由 planner 建立 SharedSourceOutput 的完整排空契约。GStreamer 同样独立通知成员离开。[GStreamer rtpbin](https://gstreamer.freedesktop.org/documentation/rtpmanager/rtpbin.html#rtpbin::on-bye-ssrc)
2. 同代的 EndGeneration 必须排在已接受数据之后。解码器和重采样器已有相应处理。编码器需排完已接受的帧，提交空帧并接收至 AVERROR_EOF，发送全部尾包后才可向下游传递代末事件。下一代使用新编码实例。EOF 才结束节点；Flush 仍按其现有语义处理。[FFmpeg 编解码 API](https://ffmpeg.org/doxygen/trunk/group__lavc__encdec.html)
3. 在调度器分别登记同代视频和音频结束，释放另一侧的合法尾包。MediaAvOutputSchedulerNode 当前接收 EOF 会永久结束，接收 EndGeneration 则报告不支持。等待两路结束后，须由封装和发送的已确认提交水位完成该代退休；不得用入队代替提交确认。
4. 关闭旧代期间如果收到新 SSRC，保留现有有界准备存储和超时约束。调用方停止与输入成员离开分别处理。ProgressTimeout 保留失败退出及首错；不能仅凭停源后超时将结果改为成功。

## 真实链路门禁

同一 120 秒输入依次执行单轮停源及双轮重入。按代核对线端接收、解码、编码提交、产包和发送的尾部区间，比较严格解码的最后音频包和最后视频帧。记录调用方停止和无进展超时的独立退出原因。纯视频、音视频和合屏连续输出共用节点，复验须覆盖双平台及四源全失源后继续输出。
