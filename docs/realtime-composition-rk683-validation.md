# RK683 四源 4K 自动发送窗口复验

复用 RK681 的 FFmpeg、realtime CLI 和 VLC 命令，运行标识替换为 rk683。源和出口配置相同，未指定最大驻留时间。runner 2254984，目标机 FFmpeg 2254995/2254996，CLI 2254997，监控 2255001，Windows FFmpeg 27556/37264，VLC 5488。

第一代视频序号 1 的 release、ready、准入检查和截止时刻分别为 9027437204、9027655283、9029512647、9067193857 ns。检查时 projected_available_ns 与 observed_now_ns 完全相等，前序发送未在该检查时刻增加等待。419240 B TS 共 319 个媒体报文，媒体服务 69.120000 ms，RTCP 预留 0.015360 ms。即使帧一就绪立即服务，距截止只有 39.538574 ms，仍缺 29.596786 ms。实际检查时缺 31.454150 ms。自动窗口对本帧不足，提前利用 mux 就绪时间或消除检查时的前序积压均无法修复本例。

CLI 自然退出 1，原始失败为 TS accepted-work admission check exceeds original deadline。目标机两源自然退出 0。第 8 秒 ps 采样 CPU 25.6%、RSS 61628 KiB。VLC 接收文件 0 B，未取得画面、音频恢复或持续漂移证据。
