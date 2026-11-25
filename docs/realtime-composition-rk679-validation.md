# RK679 自动驻留的四源 4K 图预检

以 d39b9eab 的 RKMPP Release 产物运行 RK678 的四个 FFmpeg 源、realtime CLI 和 VLC 命令，将标识换为 rk679，省略 CLI 的 `--maximum-wire-residence-ms 100`。保持四源、选中音频、4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps 和 50 Mbps 出口。runner 2072261，源 2072264、2072265、3572、8736，CLI 2072266，监控 2072268，VLC 22680。

CLI 自行退出 1，原始错误为 `Incomplete or inconsistent A/V synchronization plan: ordered startup thresholds`。退出发生在图预检；未取得可验收的发送、音画或 A/V 漂移数据。监控第 7 秒 ps 记录 CPU 21.1%、RSS 42724 KiB。本轮错误消息未区分是哪一组阈值不满足，也未报告自动驻留的具体纳秒值。
