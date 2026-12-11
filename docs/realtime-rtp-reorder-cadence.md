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
