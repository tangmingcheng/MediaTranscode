# 连续输出节目在输入重入时的 TS 时钟

WIN827 的 4K30 H.264/AAC 单源重入中，输出 SSRC 与 RTP 序号连续，51 个 RTCP SR 计数均与实际发包相符。但内层视频 PTS 从 118.993 秒退至 0.993 秒，音频从 118.974 秒退至 0.993 秒；VLC 两次报告视频迟到超过 5 秒。WIN826 同时观测到 PCR 回退约 118 秒。两轮独立测量均未给出全部迟显的单因素归因。详见 [WIN827](realtime-single-av-win827-reentry.md) 和 [WIN826](realtime-single-av-win826-reentry.md)。

## 根因与修复位置

- 每次重新取得输入后，ProjectMpegTsMuxSessionAdapter 用新的 MediaProtocolOutputActivation 创建 MediaTsMuxSession，后者重新创建 MediaTsOutputClockGenerator。其 outputNanoseconds 用“本代 sourceStart + (主钟时刻 − 本代 masterRelease)”计算输出时刻。新输入序列从零附近重新计时时，已持续播出的节目也会在下一代回到零附近。
- preparePacket 用相同公式换算 PTS 和 DTS 至 90 kHz，preparePcr 用它把主钟上的发射时刻换算至 27 MHz。回退来自同一处共享映射。每代 lastExtendedDts 的检查无法捕捉跨代回退。该路径位于协议组件，不依赖 NVENC 或 RKMPP。
- 在同一输出节目与主时钟域的生命周期内，以第一次成功激活的 sourceStart/masterRelease 为固定原点，沿用 checkedSubtract/checkedAdd 换算所有代的 PTS、DTS 与 PCR。由节目会话持有该类型化原点，经 MediaTsMuxSession::Binding 传入 generator；generation 继续控制提交与撤销，本代 activation 继续决定 preroll、PCR 发送时刻和输入调度。切换真正独立的输出会话时重新建立原点。
- 状态只需一对时刻，无需新队列、工作线程或用户配置。原点归属必须与会话和时钟标识一致；代际 purge 丢弃待发送数据时保留原点，完整会话重启时清除。若新一代最早应发的 PCR 会落在此前已发送的 PCR 之前，仍须检查发射时刻选择和已提交边界；不得以逐流钳位隐藏重叠。

## 行业依据与验收

GStreamer 按管线时钟定义 running time，并用每段的 base/start 将不同输入时间戳换算到这个共同时间轴。此处沿用其“输入代际可变，连续节目共享输出时间域”的原则。同一偏移应用于音视频及 PCR 可保留同步关系。FFmpeg 将重发节目表、标注 discontinuity 和保留原时间戳作为独立选项；标志本身不能生成连续输出时间。见 [GStreamer 同步设计](https://gstreamer.freedesktop.org/documentation/additional/design/synchronisation.html) 与 [FFmpeg MPEG-TS 复用说明](https://ffmpeg.org/ffmpeg-formats.html#mpegts)。

复验时按 33 位回绕展开线端 PTS/DTS/PCR，按流及帧重排规则核对边界，同步比较主钟间隔、PCR 与 DTS 的提前量、RTP 时间戳及 RTCP 计数。使用相同规格的双代真实链路确认现场 VLC 迟显、画面运动与持续 A/V 漂移；同一协议组件覆盖 Windows 与 RKMPP，双方均需运行同规格复验才能判定跨平台修复。
