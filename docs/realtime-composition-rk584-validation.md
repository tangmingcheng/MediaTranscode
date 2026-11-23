# rk584 RKMPP 四源重入复验

提交 3a98fa63。使用 [rk531 的独立 realtime CLI、四路 FFmpeg 和 VLC 命令](realtime-composition-rk531-validation.md)，运行标识替换为 rk584，目标库路径与 [rk571](realtime-composition-rk571-validation.md) 一致。两路目标源发送至回环，Windows 两路发送至 192.168.130.229。监控每秒采样 CLI 的 CPU、RSS 和套接字。实际启动命令为 nohup bash acceptance/rk584/run.sh 和 nohup bash acceptance/rk584/reentry.sh。两轮均使用指定的连续 120 秒源。Windows 第一轮先于目标源启动并结束。

首轮 PID 4077535、4077536、27488、12136 全部自然退出 0。VLC 36836，监控 4077539。重入源 4088058、4088059、15660、16796。独立 CLI 4077537 自然退出 1 后结束重入源，VLC 通过 RC quit 关闭。workerErrors=1，进程平均占整机 CPU 19.046244%，峰值工作集 76201984 字节。末条音频漂移 generation=1，sequence=4442，filtered_phase_ns=2267。

VLC 原生快照 02701 四格亮度均值 49.9、49.9、50.5、49.7；03301 仅前两格有画面；03601、03901、04201 四格全黑。离线执行 ffmpeg -hide_banner -nostdin -i out/acceptance/composition-rk584-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL。录制 126.62 秒，103.634717 至 126.616508 秒静音，画面与音频重入未通过。

失败视频 AU 3811 的未发布尾部被拒绝，admission_path=pending_media。留存记录没有该 AU 的前缀发布计数。适配完成至复用入口 70.343003 ms；复用就绪时距原截止仅 33.033902 ms。剩余 225412 TS 字节共 172 个媒体报文，单媒体服务已需 37.166720 ms，就绪时至少短缺 4.132818 ms。准入检查 observed_now_ns 和 projected_available_ns 均为 132801186387，至截止 132830553103 仅余 29.366716 ms，含 RTCP 预留的总服务 37.182080 ms，缺口 7.815364 ms。因此在复用就绪时，即使只计算后来仍剩余的报文，服务时间也已经不足。应进一步对照适配完成至复用入口之间的在途工作、排队及消费调度。

时间戳边界复核：writeEntered=607498202662414、sessionReady=607498202671748，两者仅相隔 9.334 µs。此前 70.343003 ms 的起点是缓冲对象创建，包含适配器等待发布、输入边驻留以及消费者取出到调用 write 的时间。FFmpegNodeRuntime 的待发布重试路径在通道成功接收后才调用 commitReservedOutput；消费者可能已获得对象，该回调时间不能当作精确入队时刻。现有 logEdgeTransfer 的 seq 按节点、边和动作分别采样，不能据此配对同一 AU。要分解本次区间，需以 generation、stream、canonicalSequence 关联成功入队和同一缓冲出队的时刻。

rk585 目标能力实测：内核 5.10.110-g1cf46ce40714-dirty 启用 CONFIG_PERF_EVENTS、CONFIG_UPROBES、CONFIG_UPROBE_EVENTS、CONFIG_BPF_EVENTS。以 gcc -Wall -Wextra -Werror -fPIE -pie -O0 构建临时进程；objdump 核实 .text 虚拟地址与文件偏移均为 0x890，observed 符号位于 0x9a4。执行 ./probe 6 "$PWD/probe" 9a4，使用 perf_event_open(pid=0,cpu=-1) 打开仅本线程的文件偏移探针，启用期间调用 observed 两次，停用后读取计数 2，退出 0。未创建全局跟踪事件。该结果确认无须修改生产库即可测量用户态函数命中；跨线程同帧配对、事件丢失与时间开销仍需单独验证。
