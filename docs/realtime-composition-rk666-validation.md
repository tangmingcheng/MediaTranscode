# RK666 四源 H.264/HEVC RTP 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP

发送器原本每次只对一个数据报取得服务预约，却在临近实际提交时重建一个 vector。5f5961bd 在预约成功后准备该报的借用描述，省去 sender 层整批容量分配及填充循环。传输 session 仍拥有重试描述，pending batch 持有负载；系统调用、错误传播及实际完成计费不变。两位独立审查者通过。队列驻留快照使用累计值，计算与报文数无关。跨平台发送器实流收益尚无对照证据。

目标机 Release 增量 8/8 成功。沿用 [RK660](realtime-composition-rk660-validation.md) 的四源、CLI、监控、Windows VLC 命令，仅将运行编号改为 rk666，使用原有普通调度。目标执行 setsid nohup bash run.sh，启动器 1396504、源 1396509/1396510、CLI 1396511、监控 1396513、Windows 源 34672/4208、VLC 32264。

首视频 AU 为 385766 编码字节。视频头在 emit 前 5.717752 ms 已被看到，音频头在 emit 后 21.143184 ms 到达，两头 dispatch 相等；顺序与 RK665 相反。该帧复用输入就绪比 emit 晚 37.419056 ms。准入时仅余 55.023726 ms，394424 TS 字节共 300 报需要媒体服务 65.027840 ms、控制余量 0.015360 ms，缺口 10.019474 ms。该 AU 未发布任何前缀，故障发生在为它准备发送描述之前。

CLI 自行退出 1，workerErrors=1，平均整机 CPU 25.371016%，峰值工作集 69480448 B，末次 filtered_phase_ns=22677。目标源清理退出 255，VLC 经 RC quit，录制 0 字节；无音画或重入证据。本轮没有施加实时线程策略或调节驻留上限。

### AAC 首包启动预算复核

`MediaAudioEncoderCapabilityProvider::verifyCandidate` 打开候选编码器并读取 frame_size、delay。同步规划复用 encoderLookaheadSamples，但该探测没有向编码器提交音频帧。运行时 AudioEncoderPacketLineageMapper::map 会跳过时间轴起点前完整的 priming 包。因此现有事实无法给出从提交第一帧到首个可发布 AAC 包之间实际成功提交了几帧，也无法将 RK666 的 21.143184 ms 全部归因于 AAC。

后续真实链路应在同一编码器实例内关联首次成功提交、首次收到包和首次非 priming 包的提交计数与单调时间，同时保留视频头和复用准入时刻。一次探测的帧数可解释该配置的启动行为，不能证明平台墙钟耗时上界。现阶段保留 100 ms 部署驻留约束。
