# RK770 四源 RTP 至 H.264 3840×2160p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 的 C 入口失败记录

以 d0ba0c55 的静态库重链仓库 C 示例。沿用 [RK768](realtime-composition-rk768-validation.md) 的四源 FFmpeg、VLC 和 C 示例参数，标识 rk770，RTP 42784，RC 42786。执行 ./sample 192.168.130.229 192.168.96.122 42784。VLC PID 18040 同时持有两个端口。目标机源 1675046/1675047、本机源 12456/37364，四源自然退出 0。示例 1675048、监控 1675051/1675054。示例自行退出 1，未进入重入阶段。

最后快照 state=5、completion=5、elapsed_ms=7624、encoded=329、worker_errors=7、rss_bytes=68751360、cpu_machine_percent=29.571。错误包含 RGA blit failed: -12、Failed to get MPP buffer: -1 与 RGA canvas synchronous tile job。约 3.2 秒内采样到的同尺寸 system-dma32 描述符数由 4 升至 341、526、623；末次 dma_free_pages=28381、total_pools_kb=0。此前 CLI 的视频游标背压未能在本轮限制住启动期间的硬件帧占用。描述符数不能直接解释为唯一物理对象数；尚需核对启动前各节点的持帧和上游队列。持续漂移和音频连续性验收未完成。

启动包使用 tcpdump -i eth0 -s 0 -c 16000 -w acceptance/rk770/start.pcap 'udp dst port 42784'，PID 1673115，在示例退出后按身份发送 INT。抓取 1159 个包、内核丢包 0。从连续的 1159 个 PT 33 RTP 包中剥离 TS，检查 188 字节同步字，再以 ffprobe -v error -select_streams a:0 -show_entries packet=pts -of csv=p=0 start.ts 检查 40 个音频包，未见 PTS 回退。VLC 临时录制 0 字节，无法完成同轮发送与重封装对照，RK769 的 DTS 告警仍待定位。
