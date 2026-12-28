# RKMPP 合屏身份适配补丁（开发中）

仅用于目标机隔离依赖；禁止应用到本机Windows FFmpeg。用户要求保留Windows已验证链路。

- mpp-lineage.patch 基于Rockchip MPP c08762ebfadeb4e986d2fed993bc7a54862d3ebe。
- ffmpeg-lineage.patch 基于本项目既有FFmpeg Rockchip ab1e61adaa21ff129caa8e01a1198156044567ed，包含原last_pkt关闭修复的基线不变。
- 这是开发检查点，双独立整批审查、最终编译及原规格真实流尚未完成；不是官方已合入补丁或成功验收版本。

补丁保存UTF-8 CRLF；目标依赖使用LF，应用前以 `sed 's/\r$//' <补丁 | git apply --check -` 在精确基线检查，再同样转换应用。两端传输原始LF补丁SHA256：MPP c4670a3a81f0dcd6913e8d30dc133ee72f290ecbc8a272b9f1fb36046273bfc5；FFmpeg 0fac2b41f1ebf384dc9857fc507e83c5fae0c09c8749c10fff1e373c5eff967f。本机已比对传输hash后转换行尾；后续修订须重新导出、更新记录。

设计、原依赖hash、独立源码目录与旧CLI回退副本见 [实施与回退](../../docs/realtime-composition-rkmpp-lineage-implementation.md)。新库仅安装项目内独立prefix，禁止覆盖系统库和原FFmpeg目录。

新增候选ffmpeg-encoder-split-readback.patch基于实际隔离FFmpeg HEAD 92aec19cedcfc55cd5ef0a8b2fff1ca998bcb696，仅暴露编码器有效split配置，双独立限定源码审查通过；尚未应用/构建，不代表完整编码进度能力。先将CRLF转LF再严格dry-run。证据及错误完成缺口见[编码完成调查](../../docs/realtime-composition-rkmpp-encoder-completion.md)。

错误完成另分为mpp-encoder-error-completion.patch（实际MPP HEAD 560734e83e7d3d8a0a2a337d07108f04f4030caa）及ffmpeg-encoder-output-validation.patch（上述FFmpeg HEAD）。两项与split读回已双审并在目标项目隔离prefix增量构建，源码/二进制回退及新hash见编码完成调查；尚未以实流证明完整能力，不是上游已合入补丁。

ffmpeg-encoder-cadence-readback.patch须在split-readback与output-validation之后应用；它补齐同事务只读drop/fps事实，已双审并在隔离prefix增量构建，实际open值与运行验收仍待完成。不能单独应用到原始FFmpeg基线。

在 cadence-readback 之后应用 ffmpeg-super-frame-retry.patch。私有选项 super_frame_retry_bits 以 bit 表示 CBR 或 VBR 超帧重编码目标，零表示关闭。启用时保留解析后的实际请求模式，FFmpeg 在配置编码器和配置输入帧后分别核对 MPP 返回的模式、I/P 阈值、重试次数、切片及丢帧配置。沿用 [MPP 的有限次重编码](https://github.com/rockchip-linux/mpp/blob/develop/mpp/codec/rc/rc_model_v2.c#L1246-L1289)，不启用丢帧。达到重试或量化上限后仍可能超出目标，发送侧继续校验实际字节和期限。

在 ffmpeg-super-frame-retry.patch 后应用 ffmpeg-encoder-extradata-length.patch。首次应用时（仅 VBR 重试）92aec19 依赖树 rkmppenc.c 原始 SHA256 为 9b0adae19ebddadb15892d886c6d081c79ca1c4889a7a1916cebcf409d9a64b9。H.264/HEVC 全局头按 MPP 有效包长声明，分配和清零仍保留 FFmpeg 要求的额外填充。仅限 RKMPP 依赖。
