# rk572 RKMPP 四源重入 C 示例失败定位

按 [rk566 实际命令](realtime-composition-rk566-capi-validation.md) 将标识替换为 rk572-capi，以当前 Release 三个静态库重新链接 C 示例，SHA-256 为 92b1983fb09145a6dbdcb5cdbae826e32e7d8cedf91226eb8ef0b72f898755e9。入口 ./example 192.168.130.229 192.168.96.122。三路 H.264、一路 HEVC RTP，源 2 选音，输出 H.264 720p30 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP。VLC PID 8948，首轮源 3805115/3805116/22624/23288 自然退出 0，示例 3805117、监控 3805119。重入源 3816231/3816233/37148/18444 在示例自然退出 1 后按 PID 清理。VLC 经 RC quit 结束。

视频 AU 4179 的首批 85 个报文在 release 后 57.361257 ms 生成，发布至协议提交历时 31.741887 ms，完成提交至复用器恢复仅 0.069418 ms。再次检查时剩余 88 个报文，115432 字节 TS，预计可用时刻至截止只剩 10.700444 ms，媒体发送至少需要 19.032320 ms，另有 RTCP 0.015360 ms。即使去掉已接纳工作带来的 0.132375 ms 等待，预算仍不足。首错 FileMuxNode 的 pending_media 准入拒绝，输入边仍排队 7 项，发送器记录 would_block=0、deadline_misses=0。需对照该 AU 首批生成前的等待和实际提交时间。CLI 与 C 入口都能触发共享链路拒绝。

VLC 录制时长 138.95 秒；ffmpeg -hide_banner -nostdin -i out/acceptance/composition-rk572-capi-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL 显示 119.684580 秒至结尾 138.945079 秒静音，未证实重入音画恢复。最终 elapsed_ms=145648、worker_errors=1、rss_bytes=66965504、cpu_machine_percent=19.193。本轮失败，保留既有候选包。
