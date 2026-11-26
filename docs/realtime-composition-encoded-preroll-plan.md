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

## RK684 之后的资源核对

合屏输出的生产者额度由 MediaRealtimeCompositionResourcePlanner 计算。编码视频包额度为 ceil(驻留秒数 × 访问单元频率) + 1，编码器保留的视频帧数来自 encoder readback。按本轮 30 fps，把 39.756653 ms 换为仅媒体服务下界 74.019840 ms，前一项从 3 个变为 4 个。此数只说明现有公式的资源影响；实际所需的启动窗口仍要计入多帧、音频和出口工作。

网络 ledger 还用驻留时长和峰值流量计算字节与报文数，并单独保留单次原子工作量的存储上界。输入启动容量的 maximumGap 也引用了 maximumResidence。协商输出时间时应核对现有已接纳额度或显式重新准入；直接覆盖共享 maximumResidence 会连带更改输入允许的间隙。

### 预滚与生产者背压

VideoEncodeNode 在调用 receivePacket 之前先申请包额度，遇到 WouldBlock 会等待额度释放。MediaFinalGraphResourceLedgerCompiler 的 minimumProgressObjects 只在建图时检查账户上限是否足以运行；运行时计数不为编码器单独保留最后一个名额。因此以 RK684 的 3 个视频包额度为例，暂存 3 个已编码包后再等第 4 个，若同一账户没有其他可释放引用，会形成相互等待。该例是代码路径分析，本轮未观察到这种死锁。

预滚持有带原额度的引用。每个账户可继续等待的前提，是所有必需上游仍有可行的生产路径；仅用当前队列长度或瞬时空余额判断不足。达到已规划的对象或字节边界时，用已有数据结束收集并执行准入；如果最低必要输入还不齐，应暴露不满足的额度及所属流。预滚期间不调用 reserveRetentionGrowth 来获得额外名额：该接口对已有账户增加预算并检查总量溢出，调用者另需证明新增预算的来源。在合屏现有静态准入中，运行时追加量没有对应的独立物理容量证明。

### RK685 后的运行期边界

RK685 的失败发生在建立 PES cursor 之前。该批工作仅媒体服务就至少需要 47.827840 ms，超过已发布时钟允许的 39.756653 ms。失败日志不能识别该 AU 与启动双头的关系；首次检查通过和后续检查失败也可能涉及两个检查采用的 PES 时钟细节差异。

逐批检查出口债务已有生产入口。MediaTsMuxSession 在 poll 中先获取 unpublishedTail 和 acceptedWorkObservation，再调用 validateTail 与 planBatch；维护包的分支另行校验 maintenanceFinish。重复实现一套队列准入或减小单批数据报数，都无法缩短整个 PES 的必要串行发送时间。

调度器在 processMedia 中固定 dispatch，以 transportLead 反推 emit，并在 emit 减去 protocolPreparationLead 时才放行给协议节点。preparePacket 核对 dispatch 与 emit 之差，PCR 原点也由同一 transportDecodeLead 推得。第一次发布前可以协商共同窗口，并同时核对音视频持有额度和网络账本。按真实量调节后续未发布批次时，已发布 PCR 和已经接纳的报文截止仍须兑现。若同代改变时钟契约，必须标明生效的 AU 边界，在 scheduler、mux 和 sender 一起交接旧工作与新工作。单独延后 dispatch 会改变音视频时间轴，单独提早 emit 可能与已经发布的 PCR 冲突。

设计审查结论：双头协商仅覆盖启动。实时队列反馈适合为尚未发布的数据选择发送批量。整场硬截止还需可证明的到达上界、服务下界及资源合同；RKMPP 编码器的 super_frame_retry_bits 和有限次重编码不能证明单帧最大输出。参见 [GStreamer QoS](https://gstreamer.freedesktop.org/documentation/additional/design/qos.html) 与 [RFC 2212](https://www.rfc-editor.org/rfc/rfc2212.html)。

### 自动模式的候选预留

合屏 TS 输出用 prepared 协议模型的最大原子工作量（wire 字节）除以部署出口容量（字节/秒），向上取整到纳秒，得到一次最大原子工作在该容量下的理想发送时间。建图将它与现有发送提前量取较大值，申请输出图队列与编码包额度。该尺寸仅限制启动时可选择的区间，实际发送提前量仍由真实首包、准备需求与预滚决定。候选内存不足时保留准备或建图失败。单个数据报队列仍按原驻留合同分批准入。

token bucket 的 B/R 描述令牌重新蓄满所需时间；它无法从已到达的编码帧推导该帧的实际发送工作量。候选预留也不能证明平台最低服务率或后续大帧能按时发完。参见 [RFC 3290 附录 A](https://www.rfc-editor.org/rfc/rfc3290.html#appendix-A)。
