# RK677 首双头网络时基复验

目标机按 377be2ff 构建 Release。沿用 RK675 的四路 FFmpeg、realtime CLI 和 Windows VLC 命令，运行标识替换为 rk677。输出 H.264 3840×2160 30 fps，VBR 8–12 Mbps，AAC 192 kbps，出口 50 Mbps，显式驻留 100 ms。runner 2029043，RKMPP 两源 2029046/2029047，CLI 2029048，监控 2029050，Windows 两源 35776/30016，VLC 30192。

CLI 自行退出 1，报错为 `Composition actual connections violate port multiplicity`。新 activation 输出端口被声明为单消费者，协议及传输计划都需要消费同一个事件。图预检在发送前拒绝启动。VLC 接收 0 B，无法评价发送期限、音画恢复或 A/V 漂移。监控在进程运行第 12 秒记录 CPU 14.2%（ps 口径），RSS 44920 KiB。
