# 音频编码提交驻留契约

## 工业依据与部署身份

[FFmpeg send/receive](https://ffmpeg.org/doxygen/trunk/group__lavc__encdec.html)要求发送受阻后接收推进，同一端重试不能依靠等待推进。共享节点保留原有单 owner、每次发送后接收至 EAGAIN 的执行方式；输出背压期间不提交新帧。

本机 `D:/mabs/build/ffmpeg-git` HEAD 为 `20054712a242c54aa19d9ae9fca7a0381a2f1397`，受版本控制文件无修改。`D:/mabs/local64/bin-video/ffmpeg.exe -version`实际返回 `N-125148-g20054712a2-g9cbd889670+3`、libavcodec `62.36.101`。release 目录、`3rds/ffmpeg/bin`与该部署目录的 `avcodec-62.dll` SHA256 均为 `F720E06FB04379BF8187094B15FD84CA24B25C8567E2842B5457C5D31CFCE621`。

这些证据仅覆盖该版本的 native `aac`。后续若实现适配器，需要同时核对 backend 名、库版本、build identity、frame size、initial padding 和样本时间基。RKMPP 的独立核对见下节。

## RKMPP 原生 AAC 核对

在 RK795 构建环境用 `ldd out/build/rk-release/media_transcode_realtime_video_cli` 核对，CLI 解析到 `out/dependency-work/ffmpeg-retry/libavcodec/libavcodec.so.62`，SHA-256 为 `ab73c4c3719c26817bbe8818fa56f414354af707b26e6c104f2bb3c85434b3e7`。该构建树 HEAD 为 `92aec19cedcfc55cd5ef0a8b2fff1ca998bcb696`。源流生成器安装目录的库哈希为 `7e81d6b42ccd8b70f32a59889c2ccb410c5ef7b67ae204eb12551e32cd91a591`，不能用生成器版本标识 CLI 的运行库。

逐文件 `cmp` 确认构建树的 aacenc.c、encode.c、audio_frame_queue.c 与目标机 ab1e61a 工作树相同。aacenc.c 第 840、849 行显示首次送入的帧进入队列但不出包，第 1123 行按编码帧大小移除样本，第 1191–1192 行给出帧长和 priming。RKMPP 原生 AAC 具备上文推导依赖的状态转换。该证据只覆盖当前原生 AAC；FIFO 的样本容量与所有阶段同时持有的来源键数量仍需分别规划。

## 上界来源

本地对应源码 `libavcodec/aacenc.c:812–822`先加入输入、首调用不出包；`:1095`每次编码从音频帧队列移除一帧；`:1164–1165`设置帧长与 priming。`audio_frame_queue.c:29–33,55–63`将初始 padding 计入首个负 PTS 包。`encode.c:544–575`允许 send 内部先生成并暂存一个包。

设 prepared 帧长为 F、initial padding 为 P。在每次发送后接收至 EAGAIN 的调用方式下，首调用保留 F、priming 包占用 P 个输出样本，提交后尚未接收的当前帧增加 F。因此该版本 native AAC 最大已提交未映射样本可由 F + P + F 推导；每个非空片段至少一个样本，片段上界可取同一样本数。这是源码推导，不是运行结果；不能将三帧常量写进共享 mapper。

未来 prepared probe 应使用相同已打开配置，逐项核对首调用无包、priming、首次真实映射、稳态一入一出及 drain。probe 只能核对已证明状态机，不能把有限观测的最大值当作硬上界；应使用独立 capability context，不消费生产 encoder。

## 本轮实际修改

本轮只保留 mapper 的发送前事务。发送前复制并验证候选区间；成功发送后只执行 noexcept swap。EAGAIN 时销毁候选、保留原 pending frame/fragments，接收后重新准备。提交后立即释放旧快照，避免接收阶段额外持有。事务为内部 move-only、单次提交对象，只在现有 lineage lock 内局部存活；其存活期间禁止其他 mapper 修改。

既有 submit 已复制整份 accumulator，再在发送后验证并提交；本轮将相同验证和分配提前至发送前。EAGAIN 重试会丢弃并重建候选，存在额外元数据分配开销。事务暂态仍有原区间和候选区间两份元数据；没有新增 PCM 拷贝。原 packet map、priming 和 reset 语义保持不变。

## 尚未解决的边界与范围

既有 provider 仍读取音频 encoding 未定义的 `context->delay`，经 `encoderDelaySamples`形成 `encoderLookaheadSamples`。当前消费者只将其加进修正命令在途样本上界，没有独立算法 lookahead 含义。后续修复应改为语义明确的在途产品，但本轮没有将 priming 或观测峰值冒充该事实。

将精确版本白名单立即作为全部同步音频转码的准入门禁，会拒绝既有 libfdk_aac、MP3、Opus、Vorbis 等 encoder，以及不同版本 native AAC。这属于支持范围收缩，未经确认不能作为常规修复交付。也不能通过未知 backend 不设界、继续使用 delay 或回退经验常量伪称边界已完成。因此本轮未保留 typed retention 产品、probe、门禁或 servo 改名代码。

下一步需为实际支持的 encoder 与部署版本取得权威状态机证据，或明确批准收窄支持范围；然后将 typed `maximumSubmittedUnmappedSamples`、片段上界与独立 priming 事实贯通 planner、builder、factory、mapper，并重新计算 command lead/FIFO 等关联产品。完整物理元数据预算亦尚未建立。

## 证据边界

驻留调查阶段仅执行了 diff 空白检查；随后主任务已完成 Release 构建和 r21 真实链路，结果见[事务验证记录](realtime-video-composition-transaction.md)，其中恢复仍 FAIL。44100 Hz、F=P=1024 时，拟采用在途项为3072样本，约69.66 ms；最终 command lead 还取决于其他队列和 measurement lead，须在后续真实规划与验收中核对，不能缩小上界绕过门禁。不得将驻留源码推导记为已实现或运行通过。

## 本次 realtime 回归实际覆盖的编码器

纯 RTP 音频入口 MediaPreparedRtpEmissionPlanner::audio 要求 AAC；TS/RTP 的 MediaTsProtocolSeriesBounds 同样检查已打开 encoder 的 codecId，项目 TS 封装还要求 AAC-LC 长帧。因此 MP3、Opus、Vorbis 不进入这两个出口的音频编码验收。共享 provider 的其他调用仍须保留，驻留产品应限于需要此契约的同步编码分支。

在各自运行环境执行 FFmpeg 的 `-hide_banner -encoders`。Windows 枚举到 aac、aac_at、libfdk_aac；RKMPP 枚举到 aac，并以 ldd 核对枚举进程实际加载 ffmpeg-retry 的 libavcodec.so.62。枚举只证明注册；MediaAudioEncoderCapabilityProvider 会先按名称尝试，再按 codecId 枚举，最终以打开及身份校验成功的实际 encoder 为准。RKMPP 当前部署只有一个 AAC 候选，因而原生 AAC 状态机可覆盖该部署此次回归；Windows 的其他 AAC 实现不可借用原生上界。

## 生产代码与目标机构建

39756473 将选定编码器打开后的 initial_padding 传到运行节点，实际 encoder 打开时逐值校验。09a06b72 移除了区间累加器为校验连续性而额外持有的首个完整 lineage，保留代际与时间线身份。两项分别通过双人独立源码审查。RKMPP 使用匹配的 FFmpeg/MPP 环境全核心增量构建，依次完成 263/263 和 29/29 个步骤，均链接 realtime CLI 并退出 0。现有租约上限尚未修改；构建结果不证明 RK792 已恢复。

Windows 的 libfdk_aac 后端从 FDK 的 nDelay（旧版 encoderDelay）设置 initial_padding；安装的 aacenc_lib.h 明确 nDelay 不包含填满 PCM 输入缓冲区所需的延迟。FFmpeg 的 libfdk-aacenc.c 在 numOutBytes 为零时不移除已提交样本，AudioToolbox 则从 converter 的 leadingFrames 读取初始填充。三者的 priming 数值不能单独证明同一提交驻留上界。

## 当前生产版本的双平台复现与账本边界

[WIN809](realtime-single-av-win809-validation.md) 在冻结版本确认实际打开原生 AAC，首个输出包前与 RK792 在同一编码节点耗尽来源租约。构图同时把同一帧槽上限传给解码、重采样、启动裁剪与编码；扩大共享选项会连带放宽上游。编码节点先对 FIFO、待提交、已提交和新输入去重，FIFO 写入又对队内及新输入校验。两处必须消费同一编码驻留产品；源阶段继续使用各自规划。

内存核算需区分每次预检临时建立的键向量、FIFO 事务复制的区间容器、容器引用的共享 lineage，以及已经归属媒体帧的 PCM。键向量容量不能直接当作 PCM 字节数，也不能把同一共享对象重复收费。双平台旧包和原始失败记录保留作回退及对照。
