# rk604 四源 H.264/HEVC RTP 转 720p30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP 重入发送间隔

按 [rk593](realtime-composition-rk593-validation.md) 执行四条 FFmpeg 命令、独立 realtime CLI 和 VLC，标识替换为 rk604；首轮 bash run.sh，重入 bash reentry.sh。目标 runner 419239、源 419243/419244、CLI 419245、监控 419247；Windows 源 23432/10532、VLC 34844。四源自然退出 0。VLC 原生 02401 帧四格灰度标准差 23.52、23.51、28.04、23.47；03601 仅第三格尚有内容，03901 全幅亮度 [0,0]。同一 CLI 上重入 runner 430970、目标源 430971/430972、Windows 源 38896/37332。

在首轮第 90 秒附近启动 tcpdump -p -i eth0 -s 0 -U -w egress.pcap 'udp and dst host 192.168.96.122 and dst port 62024'（PID 426262）。目标机在 CLI 退出后对其发 SIGINT；34660 包，内核丢弃 0。执行 python3 parser.py egress.pcap，使用 [rk602 解析代码](realtime-composition-rk602-validation.md)，媒体 RTP 序号断点 0。软件时间戳位于目标机 eth0，过滤器仅覆盖媒体端口。

重入 CLI 自然退出 1。首错 Datagram GBRA reservation misses its immutable completion deadline，全局序号 121598 的 not_before=154559162420 ns 比 not_after=154559116454 ns 晚 45966 ns。活动批次从序号 121593 开始，前五报服务 1.084800 ms、起发迟到合计 2.109817 ms、提交耗时合计 0.857514 ms，额外服务间隙为零。待处理视频 AU 4584 为 295038 字节。本轮在该大帧尚未完整发出时失败，未测得后继 222375 字节帧的发送跨度。

末尾未闭合视频 PES 已捕获 225386 个 ES 字节；首末 RTP 序号 4897–5074（含），跨越 178 个媒体报文，IP 总字节 237984。实测首末出口时间差 88.323 ms。对前 177 个 IP 包逐个以 50 Mbps 计服务时长，合计 37.860480 ms，差额 50.462520 ms。间隔中位数 402 µs；5 个超过 1 ms，最长 9.904 ms。五个长间隔扣除各自前包服务后合计 15.306160 ms，其余 172 个间隔合计仍多出 35.156360 ms。即使排除这五个长间隔的额外耗时，仍有大部分差额。该差额也可能包含其他协议工作和调度，不可全部归为迟醒。全局发送序号与媒体 RTP 序号独立。

CLI 平均整机口径 CPU 18.680255%，峰值工作集 50954240 字节，encodedPacketsPushed=51274，末次 filtered_phase_ns=11338。以 rk602 同一 silencedetect 命令分析本轮录制，119.681610–152.574240 秒静音至尾。按 PID 清理重入源，目标源退出 255，VLC 经 RC 42120 quit。重入未通过。

复核末尾区间执行 PYTHONDONTWRITEBYTECODE=1 python3 gaps.py 34482 178。按抓包索引取首末包，并另行核对 RTP 序号。代码如下。

```python
import sys, statistics
from parser import packets
start, count = map(int,sys.argv[1:])
with open('egress.pcap','rb') as f:
    rows=list(packets(f))
chosen=rows[start:start+count]
gaps=[(b[0]-a[0])/1000 for a,b in zip(chosen,chosen[1:])]
service=[a[1]*8/50 for a in chosen[:-1]]
print('first_seq',chosen[0][2],'last_seq',chosen[-1][2],'service_us',sum(service),'span_us',sum(gaps))
print('median_gap_us',statistics.median(gaps),'max_gap_us',max(gaps),'over_1ms',sum(g>1000 for g in gaps),'over_1ms_excess_us',sum(g-s for g,s in zip(gaps,service) if g>1000))
```

## 五个已提交报文的计时边界

目标 rk-release 的 Ninja 编译规则显示发送节点使用 -O3 -DNDEBUG。共享发送节点在 TrySubmit 入口读取 now；随后取得共享出口许可、取得时钟代际提交许可、准备待发条目并调用 transmit session。session 在平台提交之前预留证据并调用 drainAvailable；Linux adapter 在时间戳及 TXTIME 均未启用时直接返回，启用时才读取错误队列。Windows adapter 按未完成的时间戳 ID 查询。平台提交返回后发送节点才读取 physicalCompletedAt。因此本批 0.857514 ms 的提交区间包含用户态准备、锁等待和平台调用，现有数据不能把它全算给 sendmmsg。队列快照在预留阶段持锁，按已有总量计算平均驻留时间；它在提交区间之外。

这五个已提交报文的每包平均服务、起发迟到和提交区间分别为 216.960、421.963 和 171.503 µs。首包迟到 1289.168 µs，另外四包合计 820.649 µs。这个局部批次与 178 包抓包的覆盖范围不同。区分内核提交与用户态准备需要按同批、同线程对齐系统调用进入/退出和 TrySubmit 的两端取时；只测定时器或只用抓包间隔均无法完成这项归因。
