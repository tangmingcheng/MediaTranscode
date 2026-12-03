# WIN835 新代首个可独立解码的 H.264 访问单元

WIN835 已确认新代第一、二个 AU 的 NAL 类型均为 6、1，第三个 AU 首次含 7、8、6、6、5。线端 RTP 序号及 PTS 见 [WIN835 记录](realtime-single-av-win835-clock.md)。类型 1 表示非 IDR slice，单凭该类型无法区分 I slice 和 P slice。独立解包时前两帧缺少 PPS。该问题与已定位的末 AU 截尾分别发生在代首和代尾。

## 代码与平台证据

- 在 aed3ac3a 的同步单源路径中，MediaRealtimeRtpTranscodeGraphBuilder 把 startup.requireVideoKeyFrame 传入编码器分支。VideoEncodeNode::submitPendingFrame 在首帧设置 AV_PICTURE_TYPE_I 和 AV_FRAME_FLAG_KEY。T-ROG 实际 FFmpeg 的 h264_nvenc 帮助显示 forced-idr 默认 false。当前仓库无 forced-idr 的明确配置。目标机本地相应 FFmpeg 源 nvenc.c 的分支将强制 I 帧分别映射至 FORCEINTRA 或 FORCEIDR。只要求 I 帧不足以保证代首可随机接入。
- NVENC 官方接口分别提供强制 intra、强制 IDR 和随帧输出序列参数。接收端独立解码需要检查最终输出的 AU 及参数集可用性。MediaTsMuxSession 使用输入 AU 已有的 randomAccess 序列化，未在此处为每一代等待已验证的第一个随机接入单元。[NVIDIA 编码接口逐帧参数](https://docs.nvidia.com/video-technologies/video-codec-sdk/13.0/nvenc-video-encoder-api-prog-guide/index.html#configuring-per-frame-encode-parameters)
- 编码器按代清理会调用 avcodec_flush_buffers 并清除本节点的 lineage。FFmpeg 的 ff_nvenc_encode_flush 发送 EOS 并重置部分时序状态，NVENC 输出表面队列仍由取包路径读取。Windows planner 选择 CodecCopyOpaque，输出包通过 opaque_ref 匹配提交时的帧身份，已退休、无法解析到有效 lineage 的包在节点内被丢弃。发送在新代端口上的两幅图像不能单凭其数量判为旧代延迟输出。
- 已证实的缺口为代首输出缺少独立随机接入的强制契约。若要归因于编码器残留，需在同一次新代输入记录首帧的 generation/token、申请的 pict_type、实际 forced-idr readback，并把首批接收包的 token、实际 NAL/参数集与线端三幅逐一关联。历史 WIN835 没有保存这组观测。

本轮对 aed3ac3a 完成隔离 VS2026 Release clean-first 全核心全目标构建，配置和构建退出 0。另运行 D:/mabs/local64/bin-video/ffmpeg.exe -hide_banner -h encoder=h264_nvenc 核验部署选项；本次为源码归因，未重复实流或使用 RKMPP 目标机。
