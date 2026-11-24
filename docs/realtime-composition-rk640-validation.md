# RK640 四源 H.264/HEVC RTP 转 H.264 720p30 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP 的 200 ms 对照

目标机使用 b003d78d 的 Release 静态库重新链接 C 示例。实际执行 ./sample 192.168.130.229 192.168.96.122 --maximum-wire-residence-ms=200 42024。两轮 bash run.sh、bash reentry.sh、四路 FFmpeg、VLC、监控及音频分析同 [RK639](realtime-composition-rk639-validation.md)，运行目录和文件名前缀改为 rk640。出口保持 50 Mbps，源码和码控不变。MediaDatagramTransportPlanTemplate::activate 构造 serviceCurve 时以同一 provisionedCapacityWireBytesPerSecond 同时赋给 pacing 和 maximum，因此本次不能通过队列增长进一步提速。

首轮 runner 3568155、目标源 3568157/3568158、示例 3568159、监控 3568161、Windows 源 34696/38716、VLC 10060。VLC 第 1 帧四格灰度标准差 18.65/14.40/23.31/18.59，第 3301 帧全黑。重入 runner 3580184、目标源 3580186/3580187、Windows 源 12820/26280。第 4201 帧恢复四格，标准差 17.32/17.31/21.64/32.98。

首轮与重入八路源均自然退出 0。第二次全失源后第 7801 帧全黑，示例继续输出。核实 /proc/3568159/exe 与参数后 TERM 触发示例调用 request_stop，退出 0。VLC 由 RC 42120 quit。录制 282.91 秒，FFmpeg 检出静音 98.108413–132.281406 和 249.974649–282.907506 秒；两个区间之间音频恢复。末次 C 快照 elapsed_ms=310412、encoded=102061、worker_errors=0、RSS 65961984 字节、整机平均 CPU 18.692%，deadline_misses=0、filtered_phase_ns=11338。

200 ms 的本次四源 C 接口音画重入对照通过。该预算同时参与 senderTransportLead，单改这个参数会影响上游发送提前量；不同轮次的包到达与线程调度也不同。此轮不能确定最小可靠驻留，不能关闭 100 ms 问题；未抓物理出线证据。
