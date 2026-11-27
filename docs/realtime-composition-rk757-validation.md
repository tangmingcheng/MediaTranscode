# RK757 四源 4K30 下游通道与提交期限

实际命令沿用 [RK749](realtime-composition-rk749-validation.md)，标识替换为 rk757。目标机 CLI 869318，源 869316/869317，监控 869320/869321；本机源 26676/27592，VLC 20400。无探针。Release 增量链接成功。

逐边停机观测，数值为现存槽位/该边历史峰值。源 0 的 21→24、24→25、25→6 分别为 46/46、46/46、46/46；源 1 的 40→43、43→44、44→6 为 45/46、46/46、46/46。聚合节点 6 内部对应候选各 46。源 2 内部候选 17；源 3 内部候选 46，91→92 为 17/20、92→6 为 46/46。滤镜直接输出 26→16、45→35、69→58、93→83 分别为 0/3、1/1、0/1、0/1。独立 DMA inode 采样为 315。前三段串联通道与聚合候选同时保有大量帧引用；无法将引用数等同于物理表面数。

首错为 Datagram pacing submit differs from its active GBRA reservation。包 4648 起发 10689087057 ns，完成 10689143349 ns，预约上界 10689130007 ns，完成晚 13342 ns。数据报最终期限 10689346967 ns，协议前缀期限 10776344908 ns，原始协议期限 12762398634 ns。CLI 退出 1，目标源清理退出 255，CPU 单核口径平均 179.910938%，峰值工作集 65826816 字节，droppedBuffers=0。VLC 录制 0 字节，未完成失源重入和漂移验收。

## 背压边界核对

VideoFilterNode::submitPendingFrame 在同步滤镜提交输入前调用 reservePayload，drain 输出时将预约交给 emitFrame。因此已有申请位置足以在 FFmpeg 分配前施加背压。MediaRealtimeCompositionResourcePlanner::addOwner 对 ExternalDeviceObservedOnly 的设备帧明确按零字节、有限对象数建账，RK754 的 10207 是可达持有者引用上界。准备阶段测得的单张 5136384 字节没有变成独立设备池容量。准备存储上限的语义不能覆盖 DMA32。

串联边多次采用 queues.frame，聚合候选另外占用同量级容量。不能把一条边的容量直接当作物理表面数，更不能把每个引用按一张表面重复收费。GStreamer 的池设计将最大缓冲数绑定到池，耗尽时在 acquire 阶段背压，末引用归还后恢复。项目采用该模型须同时覆盖实际分配时机、别名最后释放、空闲池和仍被旧帧引用的上一代池；合屏失源期间还须保留其他源的实际进展。已有 RK740–743 探针只证实部分边界。参见 [GStreamer Bufferpool](https://gstreamer.freedesktop.org/documentation/additional/design/bufferpool.html)。
