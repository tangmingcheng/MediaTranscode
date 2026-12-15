# RTP 展示顺序节奏观测修复

## 问题与边界

单源 raw RTP 的 `CanonicalIntervals` 准备入口曾将首四个 marker 时间戳排序后取三个间隔的中位数。它们来自解码顺序，不一定是连续展示帧。90 kHz、实际 30 fps 的分层 B 序列 `[0,8,4,2,1,3,6,5,7] × 3000` 会错误得到 15 fps；本轮实际派生码流首四项 `0/24000/12000/3000` 则会得到 10 fps。上述计算是根因证据，不能代替修复后的真实 CLI 验收。

## 实现

复用完整 SPS/VUI 解析，发布展示重排上界。H.264 使用显式 `max_num_reorder_frames`；没有该字段时使用 Annex A 的 16 个帧缓冲区全局上界，属于规范保守界，不是经验采样窗口。允许场编码时，互补场对保守展开为至多两个 RTP AU，因此队列最多容纳 32 个待定时间戳与一个新项。HEVC 使用 SPS 中已解析各层 `sps_max_num_reorder_pics` 的最大值。

只有待定唯一展示时间戳超过该上界时才释放最早项，原有三个展示间隔的中位数观测仅消费已释放项。SSRC、信令 epoch 或协议 discontinuity 重置相应观测；超出声明界而倒退的展示时刻明确失败。SPS 后缀未完整验证时不发布重排事实。零重排且没有 timing VUI 的摄像机仍使用原四个展示时刻的观测，不要求新增公共输入、不选择第二解码器。

这仍是源节奏观测，不能将有限样本宣称为整个会话 CFR 证明。没有采用 VUI 的 nominal time_scale 直接替代固定帧率，也没有改动目标编码帧率、共同 DAG 或已存在的 SourcePresentation 路径。场编码的 RTP 时间戳单位沿原语义保留，本次只修正重排等待，未宣称新增场转帧能力。

## 依据与费用

- [ITU-T H.264](https://www.itu.int/rec/T-REC-H.264)：Annex E 的重排计数包含帧、互补场对和非配对场；Annex A 约束 DPB 帧容量。
- [FFmpeg h264_ps.c](https://github.com/FFmpeg/FFmpeg/blob/master/libavcodec/h264_ps.c)：解析显式重排限制，并在缺少限制时依据 level/DPB 推导保守界。
- [FFmpeg h264_slice.c](https://github.com/FFmpeg/FFmpeg/blob/master/libavcodec/h264_slice.c)：在待定图片超过重排界时释放展示顺序最早项。这里仅对 RTP 展示时间戳复用相同有界释放条件，不替代解码器的 POC/DPB。
- [RFC 6184](https://www.rfc-editor.org/rfc/rfc6184.html)：RTP 时间戳表示采样/展示时刻，传输顺序仍可与展示顺序不同。

新增容器为准备函数栈内 observer 的固定数组，无持久堆队列或新线程。信令读取临时副本与既有 detected() 产品同型，创建 observer 后即释放；没有跨准备阶段保留新 payload 所有者。

## 验证状态

源码差异格式检查通过；尚未由本修改者编译或运行修改后的真实链路。需要主任务统一完成 Windows Release 编译、原无 timing VUI/零重排摄像机回归、120 秒分层 B 原参数复验及 RKMPP 同规格验证，并由两名独立审查者核对 SPS 边界、时间戳回绕与 epoch 重置。未完成这些门禁前不得标为生产验收通过。

## PR55 准备诊断与晚到参数集复用（2026-12-14）

准备错误保留原 `NotInitialized`、open/analysis 期限和包/字节计数，新增 `waiting_for=matching_rtp/parameter_sets/source_cadence`，并报告重排界、待定时间戳数、已释放及所需展示时间戳数。参数集已齐但节奏未齐时，不再误报“参数集不完整”。

节奏观察器从首个已按序交付的 RTP 包开始工作，在参数集未绑定时只保留同 SSRC、连续序列的最初固定前缀。槽数为规范最大 32 个重排图片加现有 4 个展示时间戳样本；槽满后不滑动截断重排前缀。SPS/PPS 齐备后，通过同一个有界出队方法复用时间戳并锁存首个完整节奏样本。当前 marker 只处理一次；SequenceGap、SSRC/epoch 变化清理前缀与绑定，不能跨不连续区间拼接。没有重新观察媒体、第二个网络重排容器或新增堆 payload；仅栈内固定数组由 33 项变为 36 项，并有绑定期间同大小的局部副本。

复用前提沿用现有信令契约：同 epoch 不允许参数集变化，`MediaRtpVideoSignalingObserver` 发现冲突参数集必须失败。连续 SSRC/序列本身不能证明一个从未观测到的历史 SPS 与晚到 SPS 相同；本修改不宣称支持在同 epoch 隐式切换未知参数集。有限前缀仍不构成全会话 CFR 保证。

本次源码差异格式检查通过。修改后的 Windows/RKMPP 编译、晚参数集真实链路及独立复审由主任务继续，本文不将既有构建/实流结果冒充本提交验证。
