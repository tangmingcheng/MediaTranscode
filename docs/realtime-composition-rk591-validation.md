# rk591 四源启动同步超时

目标机 Release realtime CLI 对应 ed0a1c7c，SHA-256 bf99af26483a4ae2daf24441e3f5824c4f98fb9101bd43e0fa32689aeb12e63f。沿用 [rk584 四源 CLI、FFmpeg、VLC 命令](realtime-composition-rk584-validation.md)，标识改为 rk591；目标机执行 nohup bash acceptance/rk591/run.sh。Windows 两源先启动。本轮仅额外从 CLI 进程外每隔 250 ms 遍历 /proc/PID/fd，按设备号及 inode 对大小为 638976 字节的对象去重，同时记录 stat 消失项。无注入。

首轮源 PID 7885、7886、37064、30832，CLI 7887，监控 7890，描述符采样 7888，VLC 13508。独立 CLI 自然退出 1 后清理四源，目标源退出 255，VLC 经 RC quit 退出。未启动重入源。VLC 录制为零字节，未获得画面或连续 A/V 漂移。workerErrors=1，进程平均占整机 9.944439%，峰值工作集 80343040 字节。

源 2 的 A/V 启动同步在 10 秒窗口超时（code=7，operation=poll，generation=1，require_key_frame=0）。视频共 29 项，首末 PTS 为 -3968000000 和 -3034666666 ns；音频共 622 项，首末 PTS 为 -3239206349 和 11180366321 ns。最终视频候选前沿 -3034666666 ns、音频候选前沿 11203586276 ns，相差 14.238252942 秒。该差值描述候选状态，不能直接视为接收端漂移。随后取消解码所得 Cancelled 属于退出过程。

FD 采样最高 815，同次 582 个单格大小的唯一对象，stat 无消失项。错误和退出日志显示边 22、48、82、117 的视频输入包历史峰值均为 64，边 75 的元数据事件峰值为 60。源 3 缩放输出边 122 的创建记录为 93→92、RawFrame，创建时峰值 0；未获得其积压时刻的水位。上述包和事件数均不能用来核算 582 个硬件帧。本轮未复现 release fence FD 分配失败，未到达发送期限检查。应结合源 2 视频从接收、解码至启动协调器的最后进展区分停滞位置。

候选窗口复核。video_count 和 audio_count 来自超时清理前各自 presentationSnapshot 的大小，表示协调器当时持有的候选项，不提供 RTP 到包数或最后收到视频的墙钟时刻。MediaAvStartupWindowSelector 在 trimToCommonStart 下以 max(videoStart,audioStart) 为共同起点，要求视频候选前沿至少覆盖该起点加 preroll。rk591 最早音频 PTS 为 -3239206349 ns，所以任何共同起点都不早于该值。视频前沿为 -3034666666 ns，因此共同覆盖最多 204539683 ns。当前源启动策略要求 500000000 ns，至少还差 295460317 ns。即使忽略其他筛选，快照中也没有可释放的 A/V 窗口。若保持当前最早音频候选和 30 fps 节奏，仅满足这个必要条件也至少还需 9 个正常帧间隔。该计算解释了协调器拒绝释放的原因；未证明视频停在解码、排队还是输入阶段。

解码表面容量线索。目标机 ffmpeg -hide_banner -h decoder=h264_rkmpp 报告 buf_mode 默认 half。目标依赖 ffmpeg-retry/libavcodec/rkmppdec.c 对 H.264/HEVC 选 decoder_pool_size=20；在 half 模式、1280×720、无正 extra_hw_frames 时，以 mpp_buffer_group_limit_config(buf_group,0,30) 配置组。失败只写警告，所以 30 是该条件下请求的上限，尚无 rk591 的组配置返回值或占用实测。生产 DAG 把解码帧送至 VideoStartup；协调器在 Buffered 处保留负载。rk528 与 rk591 两轮均在首次启动以 29 个视频候选超时；rk528 的节点 66 已发布 57 帧，视频 RTP 接收端随后丢包。候选数量和请求上限接近，值得在同一源组直接测 limit 返回值、使用情况和下游保留引用；不能用 29 推定池已满。协调器自身超过候选数或字节上限会明确返回 StartupCapacityExceeded，本轮首错为 StartupTimeout。此处为解码器池，区别于 rk590 实测的缩放输出池。
