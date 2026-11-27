# RK764 四源 4K30 自动协议期限与重入

FFmpeg、独立 realtime CLI、VLC 命令沿用 [RK749](realtime-composition-rk749-validation.md)，标识替换为 rk764；重入重跑四个 FFmpeg 源命令，各源输出名称 source0 至 source3 对应替换为 re0 至 re3。初代目标源 1322122/1322123、CLI 1322124、监控 1322126/1322128，本机源 17736/34732、VLC 37520；重入目标源 1335870/1335871，本机源 9660/19680。内存采样沿用 RK749 的 fdinfo 去重计数，在每次扫描前读 /proc/uptime、/proc/zoneinfo 的 DMA 区 pages free 和 /sys/kernel/dma_heap/total_pools_kb。

首代目标源完整结束，退出均为 0。至 CLI 运行 2 分 3 秒时两者均已退出；本机清理首代源后保留 CLI/VLC，再启动四路第二代输入。VLC 本机 RC 执行 stats、status、snapshot。demux 收到 222930 KiB，约 10265 kb/s，损坏计数 0、不连续计数 6；解码视频、显示视频及音频解码计数均为 0。快照命令返回 0 但没有图片，shutdown 后录制仍为 0 字节。本轮核验过 RTP 监听 PID，未同时核验 RC 监听 PID。RK765 启动前发现旧 RK749 VLC 占用同一组端口，因此上述 RC 统计不能可靠归属于 RK764 的 VLC；本轮接收端解码状态未验证。本轮没有四格、黑屏、静音及恢复的画面或音频证明。

CLI 在重入阶段以 InvalidArgument: RTCP sender report exceeded maximum lateness 退出 1。报告生成阶段仍有独立迟到判定。本轮没有复现 GBRA 报文预约失败，未完成持续漂移验收。平均单核口径 CPU 134.530900%，峰值工作集 67993600 字节，droppedBuffers=0。退出时各源候选占用 17/17/16/0，各自容量 109。实测快照中同尺寸 DMA 对象有 392 个，堆缓存 1250640 kB；终止前末次 43 个、3001224 kB。源表面分配按 1920×1080 NV12、宽高乘 5/4 后对齐 64，尺寸 2432×1408×1.5=5136384 字节，与 RK763 失败申请相符。

RK765 发流前核实旧 RK749 VLC PID 26396 占用 RTP 42024 和 RC 42120，清理该进程及其 145 张遗留 PNG。RK765 改为 RTP 42764、RC 42766，核对两端均属于新 VLC PID 15288。
