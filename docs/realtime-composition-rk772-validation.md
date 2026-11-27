# RK772 四源 RTP 至 H.264 3840×2160p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 的逐帧释放背压复验

生产提交 f5d0ee5d。RKMPP Release CLI、静态库增量构建及 C 示例链接成功。实际示例、FFmpeg、VLC 与 [RK771](realtime-composition-rk771-validation.md) 同规格，运行标识 rk772，执行 ./sample 192.168.130.229 192.168.96.122 42792，VLC 使用 RTP 42792、RC 42794，两个端口均归属 19392。目标源 1776145/1776146、示例 1776147、监控 1776149/1776151，本机源 25828/39644；四源自然退出 0。C 示例在 elapsed_ms=8166 时退出 1，encoded=315、worker_errors=3、rss_bytes=77414400、cpu_machine_percent=31.509。首错 av_buffersink_get_frame(video) failed: Cannot allocate memory (native=-12)。未进入重入，短段原始漂移相位 9070–9071 ns。

四路提取器至硬件传输队列末次占用均为 1，历史峰值依次为 15/13/13/15（包含原子批）。协调器至绑定器的队列占用/峰值为 103/103、103/103、103/103、85/85。已提交 30 帧，聚合候选为 28/29/29/2。5136384 字节的 system-dma32 按 exporter/inode 去重峰值 571。这证明活动释放背压已生效，同时暴露了上游普通元数据队列实际持有媒体对象的问题。

tcpdump -i eth0 -s 0 -c 16000 -w acceptance/rk772/start.pcap 'udp dst port 42792'（PID 1756465）在示例失败后按身份停止，1134 包、内核丢包 0。按 RTP 序号和 TS 同步字重组，序号无缺口，ffprobe -v error -select_streams a:0 -show_entries packet=dts -of csv=p=0 start.ts 的 38 个音频 DTS 无回退。VLC 录制 0 字节，无法验证同轮两端 DTS 差异。
