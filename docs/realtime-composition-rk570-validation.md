# rk570 RKMPP 四源重入尾部准入定位

生产提交 6fa9d82f，realtime CLI SHA-256 为 577779e5384680a393dfaef4cc239511c183689446dbbbe4d2398b282ea3e0ad。沿用 [rk564](realtime-composition-rk564-validation.md) 的 CLI、两段 Bash、五条 Windows 命令，运行标识替换为 rk570。首轮源 3719760/3719761/27280/17564 自然退出 0；原 CLI 3719762 存活，监控 3719764，VLC 28256。重入源 3731185/3731186/2456/35100。CLI 自然退出 1 后清理四个重入源，目标源退出 255；VLC 经 RC 42120 quit 退出。

首错为 AU 4381 的 pending_media 尾部检查。observed_now_ns、projected_available_ns、available_ns 均为 150230708822，deadline_ns=150265840522，剩余 35.131700 ms；276360 字节 TS 分为 210 个媒体报文，媒体需 45.561600 ms，单独已超出 10.429900 ms；RTCP 另预留 0.015360 ms。本次准入起点就是实际采样时刻，既有工作预计占用与维护推演均未将该时刻推后。

该帧编码包 270320 字节，成功送编码器调用耗时 4.729746 ms。适配完成 602684386707901 至进入复用器 602684459012412 steady ns，历时 72.304511 ms。复用就绪时可用 38.394338 ms，即使立即检查也不足以容纳剩余媒体。前一视频帧 4380 为 112183 字节，两个前缀从发布至协议提交累计 33.662693 ms，其中最长一个的完整区间（602684424153283–602684454879134）落在本帧的 72.304511 ms 内。该区间长 30.725851 ms；在剩余的 41.578660 ms 中，37.445382 ms 位于这段提交之前，4.133278 ms 位于其后。前一帧另一前缀的单独起止未记录，不能把两段差额都计作空闲。

VLC 录制 145.68 秒，快照 04201、04501、04801 均全黑。命令 ffmpeg -hide_banner -nostdin -i out/acceptance/composition-rk570-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL 测得静音 119.682789–145.678163 秒至结束。未证实第二代音画恢复。最终 workerErrors=1、整机平均 CPU 18.933504%、峰值工作集 64774144 字节；最后音频漂移为第一代序号 5128、滤后相位 11338 ns。候选包未更新。

## 时间戳对应的交接点

MediaTsAccessUnitBuffer::create 在适配器发布之前记录 adaptedCreated；ProjectMpegTsMuxSessionAdapter::write 在函数入口记录 writeEntered。FileMuxNode::process 在 Streaming 阶段优先处理 hasPendingOutput()，有未完成 AU、已调度批次或启动维护时先 pollOrWait，再考虑从输入边取下一帧。该单 AU 所有权约束也由 write 内的 hasPendingEmission() 校验执行。72.304511 ms 因此覆盖适配端待发布、边上排队和消费者取出后至 write 的时间；现有时间戳无法单独测得每一项。实际 write 入口至 sessionReady 仅 7001 ns。定位重点是最长提交前的 37.445382 ms，需按同一 AU 的发布与取出边界区分背压和输入边驻留。
