# rk610 四源 RTP 至 720p30 H.264 VBR / AAC 的 C 入口验证

结果为失败。使用 rk609 同一构建来源与连续 120 秒源。源 0、1 在 RKMPP 回环，源 2、3 从 Windows 输入；选源 2 的 AAC。沿用 rk609 实际 FFmpeg/VLC 命令，将产物标识替换为 rk610。目标机在 acceptance/rk610 执行 `bash run.sh`，调用 `./sample 192.168.130.229 192.168.96.122`。示例临时副本将两路本地绑定改为 127.0.0.1、输出改为 42024。Windows VLC 接收 `rtp://@:42024`。[完整源与接收命令](realtime-composition-rk609-validation.md)

目标机运行器 2588778，源 2588780/2588781，C 示例 2588782，监控 2588789；Windows 源 27688/11044，VLC 8876。四个源均自然退出 0，VLC 经 RC 42120 quit 关闭。VLC 帧 00901 的四象限灰度标准差依次为 22.73、22.71、26.86、19.49。

C 示例在 49303 ms 自然退出 1，worker_errors=1，末次整机 CPU 21.999%，轮询峰值 RSS 55776 KiB。首错路径 pending_media，observed_now_ns=49197706276，projected_available_ns=49197761358，deadline_ns=49199480069。剩余 24440 字节、19 个媒体报文，媒体服务 4032000 ns 加 RTCP 预留 15360 ns，而预计窗口只有 1718711 ns。即使从 observed_now 开始，媒体仍会超期。该证据把问题范围扩展至首次持续输入阶段。未进入失源或重入，未完成音频恢复及持续漂移验证。本轮不满足打包条件。
