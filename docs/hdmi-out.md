# HDMI OUT 实施与验收

[已批准设计](https://chatgpt.com/space/page_9a25e9e325a08191b5d172147ef68fe6) · [逐项矩阵](hdmi-out-matrix.md)

## 顺序与边界

1. M1 先 Linux RKMPP 专用屏，再 Windows 登录桌面全屏。统一 Session 和 planner 契约，复用解码或采集帧分支，硬件像素禁止经 CPU。先直显再并行网络编码。硬件及资源证据不足时显式报告。
2. M2 增加 Linux 桌面全屏、设备枚举和事件、机器级映射、跨进程端口独占及异常恢复。等待设备时保留绑定。
3. M3 验证可选 PCM、共享与独占、多声道及同步，音频失联时视频继续。
4. M4 统一异构输入时间轴、文件暂停与循环、共享资源预算、背压和恢复 FIFO。
5. M5 逐输出验证画布、裁剪、适配、硬件 HDR 转 SDR 和失源补黑。
6. M6 验证独立混音、平滑过渡、音轨缺失补静音。
7. M7 验证完整 DAG 事务、按依赖判冲突、取消、超时及原子回滚。SDK 和两个 CLI 共用配置与控制路径。
8. M8 复核全链路、长稳和五组外测。仅外测因现场条件可延期，其余门禁保持。

## 验收证据

指定 test-continuous-120s.mp4 用于基础矩阵。同编码也需硬解硬编。先确认屏幕与 VLC，逐条提示拔出 HDMI OUT 和原口复接，分别等待确认。检查发送时间线、VLC、显示恢复、CPU、内存、队列、漂移及退出原因。独立电脑向 HDMI IN 供源，输入断开另测。逐项记录命令、规格、RC、原始错误和结果。未实测不得计通过。

独立画面矩阵用至少 120 秒的原生连续素材，覆盖等尺寸、缩放及不同刷新率。内部按源记录接收至提交的延迟分布和超限丢弃。平台反馈单列。外测为 RKMPP 采集直显及两平台网络直显、并行编码各一组，现场不便拍摄，暂待验。

## RKMPP 基线

2026-12-23，本地 160aa7d9。目标工程无 Git 元数据，仅确认 RealtimeVideoOutputOptions.h 哈希一致。启用 mtenv 和 ffenv 后运行 /home/tang/MediaTranscode/out/build/rk-release/media_transcode_realtime_video_cli --help，退出 0，仅列出 udp、rtp、rtsp 输出，另报 mpp_platform: client 12 driver is not ready!。这不是媒体链路验收。

card0 的 HDMI-A-1 未连接，HDMI-A-2 为 3840×2160p30，Xorg 持有 DRM master。参考 [kmssink](https://gstreamer.freedesktop.org/documentation/kms/index.html) 和 [DRM UAPI](https://docs.kernel.org/gpu/drm-uapi.html)，先枚举连接器、CRTC 和 plane，再验证模式及帧格式。不得抢占桌面。采集端 RgaCaptureFrames 已生成 DRM PRIME NV12，实际导入与扫描输出仍待验证。
