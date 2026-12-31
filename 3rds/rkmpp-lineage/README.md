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

在 cadence-readback 之后应用 ffmpeg-super-frame-retry.patch。私有选项 super_frame_retry_bits 以 bit 表示 CBR 或 VBR 超帧重编码目标，零表示关闭。启用时保留解析后的实际请求模式，FFmpeg 在配置编码器和配置输入帧后分别核对 MPP 返回的模式、I/P 阈值、重试次数、切片及丢帧配置。该补丁只证明配置。RK3588 的 [双任务非阻塞路径](https://github.com/rockchip-linux/mpp/blob/develop/mpp/codec/mpp_enc_impl.c#L3274-L3339) 没有调用普通线程的重试检查。D18 已复现 HEVC CBR 读回允许重试、实际检查为零。不可据此开启 CBR 重试或替换默认库。发送侧仍须校验实际字节和期限。

在 ffmpeg-super-frame-retry.patch 后应用 ffmpeg-encoder-extradata-length.patch。首次应用时（仅 VBR 重试）92aec19 依赖树 rkmppenc.c 原始 SHA256 为 9b0adae19ebddadb15892d886c6d081c79ca1c4889a7a1916cebcf409d9a64b9。H.264/HEVC 全局头按 MPP 有效包长声明，分配和清零仍保留 FFmpeg 要求的额外填充。仅限 RKMPP 依赖。

## RK3588 的 H.264 和 HEVC 异步 CBR 重编码

.229 于 2026-12-29 更新为 `FFmpeg 92aec19-mt-pps-cbr-0bba7904` 与 `MPP 560734e83-mt-async-reencode-thread-a8865b46`。`ffenv on` 使用 `/home/tang/ffmpeg-rkmpp-92aec19-pps-cbr-thread-a8865b46`。以 VERSION、SHA256SUMS、pkg-config 的编译路径及实际进程映射核对版本，原始 ABI 号不变。D25 父目录 `/home/tang/ffmpeg-rkmpp-92aec19-pps-cbr` 保留供回退，验证范围及配置备份见 [D67](../../docs/hdmi-out.md)。

1. 在 .229 已有 MPP 560734e83 的工程依赖基线上，依次应用 `mpp-async-frame-reencode.patch`、`mpp-intra-reencode-qp.patch`。
2. 在 92aec19 的 PPS 基线上应用 `ffmpeg-async-cbr-reencode.patch`。应用前 rkmppenc.c / .h 的 SHA256 分别为 `f857fd22fc3ee7587f7c2fee121d7bdefa20e2ded2caeb71bdc3ccb8a9ad9422`、`f7b9e6d7e0dde553db0604541e2a67bfc58632487bf10944710feb265ecfb792`。
3. 对照 `mpp_init_async_reencode_v2` 的 MPP 导出与 libavcodec 弱引用。在启用 CBR 重试的实际编码器上检查 `effective_cbr_reencode` 及模式、帧大小优先级、门限、重试次数、切片和丢帧读回。缺失配套能力时拒绝该配置。

仅明确要求异步 CBR 重试的 AVC/HEVC 使用单硬件任务，当前图像完成硬件反馈及最终结算后再推进参考帧。超过或等于门限时按 [oneVPL 的 GetNewQP](https://github.com/intel/vpl-gpu-rt/blob/739358b5724c7190440e3658caeec38d1baf11eb/_studio/enctools/src/mfx_enctools_brc.cpp#L388-L419) 选择重试量化值。一次重试仍可能超过目标，必须保留发送侧实际字节和期限校验。D22、D23 仅复测过双输出离线等待时的网络连续性，接屏与物理拔插仍需验收。

在 D25 的 560734e83-mt-async-reencode-0bba7904 源树上应用 `mpp-encoder-thread-result.patch`（LF SHA256 `759fd1ddd6c43286ab86b06ad723f6d09971b1fa2ae50268283f27d1023b41a4`）。D48 观察到 H.264 编码器启动失败，旧实现未记录创建返回值，无法排除真实系统错误。[POSIX 线程调度](https://man7.org/linux/man-pages/man3/pthread_create.3.html)允许工作线程先进入等待。与 [FFmpeg 工作线程](https://github.com/FFmpeg/FFmpeg/blob/master/libavutil/slicethread.c#L175) 相同，直接检查创建结果，编码器保留原生错误码，失败仍沿 mpp_init → mpp_clear 回收。内部 osal 启动函数改返 int，须重编整套 MPP。沿用原线程、锁、任务数、帧所有权及背压，不轮询或重试，不改变码率合同。在 D52 的隔离版本通过原规格复测后，将配套库一起启用。编译用 .pc 的 libdir、includedir 和私有依赖也必须指向同一前缀。
