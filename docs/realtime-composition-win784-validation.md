# WIN784 四源 RTP 至 H.264 3840×2160p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 播放迟显对照

生产版本 9e6b081e。按 [WIN783](realtime-composition-win783-validation.md) 运行单轮同规格命令，标识 win784、RTP 42840、RC 42842。VLC 保留 display 与文件录制，移除 --video-filter=scene 及 --scene-* 选项。VLC 18500 持有两个端口。四源 FFmpeg 35128/36600/6844/11968 自然退出 0，全失源后 CLI 33148 继续输出，核实控制台后 caller stop 退出 0。VLC 通过 RC stop、quit 关闭。

VLC 日志的 picture is too late 告警由 WIN783 的 101 条、最大 319 ms，变为本轮 1 条、44 ms。这是两次独立的 120 秒实流运行，支持定时生成 4K PNG 快照会干扰本机播放观测；单次对照不能证明每一条迟显都来自快照。

使用 WIN783 的 ffprobe 和逐格解码比对命令，将输入录制替换为 composition-win784-received.ts。3735 个视频包，排序后相邻呈现时间戳最大 3226 tick（35.84 ms），无超过 50 ms 的间隔。帧号 90–3300 内逐格检出 26/27/24/27 段至少六帧间隔的近静止画面；对应原素材在相同区间的平均灰度差最高 0.236，均低于同一阈值 0.255。各格匹配偏移分别为 +2/+30/+30/+60 帧，抽样中位相关度均超过 0.998。rawvideo 提取仍在启动段提示两次非严格递增 DTS。该方法未覆盖更短的卡顿或微小区域运动。CLI 最终 workerErrors=0、droppedBuffers=0、平均进程整机 CPU 2.087%、峰值工作集 442118144 字节，原始相位采样最大绝对值 18142 ns。

同期将 9e6b081e 三文件修改同步到 RKMPP，首次在仅启用 mtenv、ffenv 的环境链接失败，libavcodec.so 缺少 mpp_frame_set_user_data 等符号。恢复 RK777 已验证的项目专用 FFmpeg、MPP 运行库搜索路径后，原构建目录全核增量构建 realtime CLI 和 beta 目标退出 0。
