# 实时合屏自动发送窗口的准备与激活计划

实施起点为 77f85b8f。RK683 在没有前序服务积压时仍缺 29.597 ms，说明现有自动窗口不能覆盖该帧。显式驻留上限继续约束每个已接纳任务。

## 数据可用的位置

编码预检的 encodeProbeFrame 清零探测图像，用于识别包格式及色彩信息。生产源的编码字节在共享 A/V scheduler 的同代首头可见。当前 activateEncodedHeads 只向 prepareEncodedOutput 传递首个解码时刻及固定提前量。真实 TS 几何在 mux 内才可用，而 mux 依赖 activation。若 scheduler 等待现有下游完成预滚，将形成循环等待。

## 准备与绑定

1. 将协议准备拆为可在 canonical 时间下执行的大小规划和激活后的绝对时间绑定。复用实际视频 framing、ADTS、PES、TS 分包以及 RTP 的字节计算。相对准备不得消耗线上连续计数、RTP 序号或提交绝对 PCR。使用同一生产编码器和现有存储 credit，保留编码输出引用。
2. 在发布 activation 前，对已准备的音视频按解码顺序累计实际线上服务需求，计入维护与共享出口已接纳的工作。估算共享出口可用时刻与预留成功分别验证。联合算出满足各截止的共同启动提前量，同时向协议与 transport 提交同代契约。窗口来源为 DeploymentLimit 时执行原上限。自动模式的已准备工作使用实际需求，资源边界须独立核对。
3. 在同代中保持 A/V 时间映射。后续大帧仍逐批准入。源重入沿用输出代；清空、终止和代切换均须释放暂存引用与预留。若要在输出期间重协商延迟，需要另行实现共同的接收播放时间转换，验证 PCR/DTS、连续音频及画面。首头及首 GOP 的观测只覆盖已发生的数据。
4. 核对共享链路的 scheduled AU adapter、mux session、TS clock generator、datagram schedule。它们当前都要求 dispatch 减 emit 等于静态计划值。仅修改 sender 或启动 masterRelease 无法改变允许使用的窗口。

## 验证

沿用 RK683 的四源 4K、50 Mbps 出口规格。检查首次大帧、后续连续大帧、全失源和局部重入，记录每个失败点的就绪时刻、实际服务字节、前序债务和原截止。核对 VLC 快照、选中音频、持续漂移、内存与 CPU。显式 100 ms 运行另行验收。共享路径需要同规格 Windows realtime 对照。

行业依据为 [GStreamer 延迟协商](https://gstreamer.freedesktop.org/documentation/additional/design/latency.html) 和 [WebRTC paced sending](https://webrtc.googlesource.com/src/+/main/modules/pacing/g3doc/index.md)。前者协调多个分支的播放延迟，后者利用实际队列工作量处理编码突发。两者都不能把一次成功观测转成硬实时承诺。
