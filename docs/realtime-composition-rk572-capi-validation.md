# rk572 RKMPP 四源重入 C 示例失败定位

按 [rk566 实际命令](realtime-composition-rk566-capi-validation.md) 将标识替换为 rk572-capi，以当前 Release 三个静态库重新链接 C 示例，SHA-256 为 92b1983fb09145a6dbdcb5cdbae826e32e7d8cedf91226eb8ef0b72f898755e9。入口 ./example 192.168.130.229 192.168.96.122。三路 H.264、一路 HEVC RTP，源 2 选音，输出 H.264 720p30 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP。VLC PID 8948，首轮源 3805115/3805116/22624/23288 自然退出 0，示例 3805117、监控 3805119。重入源 3816231/3816233/37148/18444 在示例自然退出 1 后按 PID 清理。VLC 经 RC quit 结束。

视频 AU 4179 的首批 85 个报文在 release 后 57.361257 ms 生成，发布至协议提交历时 31.741887 ms，完成提交至复用器恢复仅 0.069418 ms。再次检查时剩余 88 个报文，115432 字节 TS，预计可用时刻至截止只剩 10.700444 ms，媒体发送至少需要 19.032320 ms，另有 RTCP 0.015360 ms。即使去掉已接纳工作带来的 0.132375 ms 等待，预算仍不足。首错 FileMuxNode 的 pending_media 准入拒绝，输入边仍排队 7 项，发送器记录 would_block=0、deadline_misses=0。需对照该 AU 首批生成前的等待和实际提交时间。CLI 与 C 入口都能触发共享链路拒绝。

VLC 录制时长 138.95 秒；ffmpeg -hide_banner -nostdin -i out/acceptance/composition-rk572-capi-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL 显示 119.684580 秒至结尾 138.945079 秒静音，未证实重入音画恢复。最终 elapsed_ms=145648、worker_errors=1、rss_bytes=66965504、cpu_machine_percent=19.193。本轮失败，保留既有候选包。

## 与 Windows 共享链路的对照

[Windows r563](realtime-composition-r563-validation.md) 在首轮视频 AU 3009 已复现同一 TS 准入错误：编码提交调用耗时 39.584400 ms，复用就绪时剩余 2.719734 ms，准入时剩余 2.652234 ms，服务需要 5.192320 ms。该次耗尽预算发生在首批发送前。RKMPP 本次视频 AU 4179 已提交首批，尾部检查才失败。两平台都有发送余量不足的实测证据；Windows 的编码耗时不能解释 RKMPP 的 57.361257 ms，也不能据此判定 Linux 调度是共同根因。

共享 MediaAccessUnitProcessingTrace 在 State 级别记录 scheduled_created、adapter_dequeued、adapted_created、write_entered、session_ready，均使用 steady 时钟；另有 emit、ready、dispatch 的 master 时间。按同一 generation、stream、canonical_sequence 关联 au_processing_trace 和 ts_prefix_commit_summary，即可拆分调度缓冲创建至适配取出、适配处理、适配完成至复用入口、复用入口至就绪。用 master 时间比较 ready 与首批产生，不能将 steady 时间直接与 release 相减。adapted_created 到 write_entered 仍合并了发布等待和输入边排队。rk572 清理前只归档了首批产生和提交证据，未归档 AU 4179 的逐段记录，该部分无法追补。下次失败清理前应保留同一 AU 的两条完整记录及首批产生时刻。
