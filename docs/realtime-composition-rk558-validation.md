# RKMPP 四源合屏 rk558 首轮退出

本轮未通过。使用 b72c821c 的 RKMPP Release realtime CLI，SHA-256 为 8e0f9a467dc1e0c19dd90311975b0363a1030e713576b68b837213ecd8e6307e。使用普通调度，未启用内核跟踪。输入为三路 H.264、一路 HEVC，选源 2 的 AAC。输出为 1280×720p30 H.264 VBR 8–12 Mbps、AAC 192 kbps、TS/RTP，发送速率 50 Mbps，预算 100 ms。

实际 CLI、FFmpeg、VLC 命令沿用 [rk531 命令记录](realtime-composition-rk531-validation.md)，将运行标识 rk531 替换为 rk558，目标机在 LD_LIBRARY_PATH 前加 /home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavcodec。目标机执行 `nohup bash acceptance/rk558/run.sh >acceptance/rk558/runner.log 2>&1 &`。首轮 FFmpeg PID 为目标机 3320887、3320888，本机 2876、33184，均自然退出 0。目标机 CLI 3320889 自然退出 1，监控 PID 3320891。本机 VLC 2924 通过 RC 退出。目标机在 CLI 退出后跳过重入，本机重入源 27008、23400 已终止。

发送线程在会话主时钟 103.064 s 为包 98802 预留服务时间时失败。最早开始时间 103064469837 ns，最晚开始时间 103064394670 ns，相差 75.167 µs。前一包 98801 已提交。当前批次已提交 33 包，总服务时间 7159680 ns，累计开始迟到 2377913 ns，累计提交调用时间 1495400 ns。32 次等待的目标迟到累计 1553084 ns。各指标观察的区间有重叠，不可相加归因。

该批次最大目标迟到发生于包 98783，要求等待 169418 ns，等待 API 耗时 340381 ns，API 前后另耗 4667 和 4375 ns，下一次采样超过目标 180005 ns。此包与失败包相隔 19 个序号，单次迟醒与最终缺口之间的因果贡献仍未量化。Windows r554 曾完成两轮，r553 的失败发生在视频进入复用之前；尚无两平台同一发送故障的证据。

VLC 接收文件经 ffprobe 检出 H.264 1280×720 和 AAC，时长 99.683811 秒。最后一次 ps 采样为进程累计平均 159% CPU、RSS 55088 KiB。没有取得同会话失源、静音、恢复和连续 A/V 漂移的完整证据。此轮不计入发布验收。
