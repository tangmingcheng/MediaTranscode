# RKMPP 定时发送能力实测 rk532

现行链路是 RKMPP eth0 → T-ROG 192.168.96.122。使用真实网卡和接收端抓包证明：当前 mq/pfifo_fast 配置下，即使内核接受 SO_TXTIME 和 SCM_TXTIME，UDP 报文仍可在请求时刻之前到达。当前生产 planner 不能据此启用批量预提交。此次为平台诊断，没有运行合屏 CLI。

## 真实出口

目标机 Python 进程 2055352 以 CLOCK_MONOTONIC 构造 sock_txtime（flags=0），在 349895072533495 ns 设定目标 350015072533495 ns，单次 sendmsg 向 192.168.96.122:62029 提交 22 字节 mt-rk532-physical-23ab，控制消息为 SOL_SOCKET/SCM_TXTIME 的 64 位目标时间。T-ROG 先运行以下命令，抓包结束后才通过 SSH 再读目标机同一单调时钟，得到 349910866338063 ns。因此对端收到有效载荷时距目标时刻至少还有 104.206195432 秒，无需假定两机时钟同步。

```powershell
& 'D:/Wireshark/dumpcap.exe' -i '\Device\NPF_{9F7430E9-3A7B-4738-9F92-9B18AA0D18EC}' -f 'udp and src host 192.168.130.229 and dst host 192.168.96.122 and dst port 62029' -c 1 -a duration:90 -w 'D:/Code/MyCode/MediaTranscode/out/acceptance/rk532-edt.pcapng'
& 'D:/Wireshark/tshark.exe' -r 'out/acceptance/rk532-edt.pcapng' -T fields -e ip.src -e ip.dst -e udp.dstport -e udp.payload
```

抓取 1 包、丢 0 包，接收载荷与原文逐字节相同。另一次 50 ms 目标的本机 AF_PACKET 观察早于目标 49.918 ms（进程 2039120）；一次端口 62028 的应用层回声双方超时（目标发送进程 2043232），不据此推断线路时序。

## 隔离对照

运行 `unshare --net python3 acceptance/rk532/fq.py`，只在子网络命名空间的 lo 安装 fq。每组 85 报，间隔 216960 ns。进程 2031593 的 fq 接收跨度 18.216339 ms，默认队列为 0.986141 ms；fq 记录 85 次节流。进程 2035214 复核时 fq 的最短接收间隔 205337 ns，按每报 1356 字节、50 Mbps 计算，接收侧相对一报突发上限的最大额外聚集为 97 字节。这是回环接收数据，不能证明 eth0 的线路突发上限。生产网卡配置前后均为 mq/pfifo_fast。

[Linux 5.10 sch_fq 实现](https://github.com/torvalds/linux/blob/v5.10/net/sched/sch_fq.c)说明软件队列按合格发送时刻调度。后续若评估内核发送，应同时验证实际路由队列、物理发送间隔、共享出口服务记账、取消和异步错误；不得将 sendmsg 入核成功当作按时发送。现有用户态发送器继续作为本部署路径。

隔离脚本核心如下（第二次复核另按接收时间计算区间字节差）。
```python
import os,socket,struct,time,subprocess
from pathlib import Path
print('pid',os.getpid(),flush=True)
subprocess.run(['ip','link','set','lo','up'],check=True)
for mode in ('default','fq'):
 if mode=='fq':subprocess.run(['tc','qdisc','add','dev','lo','root','fq'],check=True)
 with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as rx,socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as tx:
  rx.bind(('127.0.0.1',0));rx.settimeout(2);rx.setsockopt(socket.SOL_SOCKET,35,1)
  tx.setsockopt(socket.SOL_SOCKET,61,struct.pack('=iI',time.CLOCK_MONOTONIC,0))
  t0=time.monotonic_ns();wall=time.time_ns();t1=time.monotonic_ns()
  offset=wall-(t0+t1)//2
  first=t1+20000000; period=216960; count=85
  for n in range(count):
   tx.sendmsg([struct.pack('!I',n)+bytes(1312)],[(socket.SOL_SOCKET,61,struct.pack('=Q',first+n*period))],0,rx.getsockname())
  enqueued=time.monotonic_ns()
  stamps=[];seq=[]
  for n in range(count):
   data,anc,_,_=rx.recvmsg(1400,128)
   sec,ns=struct.unpack('ll',next(v for level,typ,v in anc if level==socket.SOL_SOCKET and typ==35))
   stamps.append(sec*1000000000+ns-offset);seq.append(struct.unpack('!I',data[:4])[0])
  assert seq==list(range(count))
  gaps=[b-a for a,b in zip(stamps,stamps[1:])]
  late=[t-(first+i*period) for i,t in enumerate(stamps)]
  print(mode,'submit_ahead_ns',first-enqueued,'offset_sample_width_ns',t1-t0,'min_max_arrival_minus_target_ns',min(late),max(late),'min_max_gap_ns',min(gaps),max(gaps),'receive_span_ns',stamps[-1]-stamps[0])
 subprocess.run(['tc','-s','qdisc','show','dev','lo'],check=True)
```

本轮抓包、目标机两个脚本和两个日志已按清单删除，目标机本轮五个诊断 PID 均已退出。

## 目标机逐报等待对照

生产发送器使用 MediaNodeWakeup 的可中断条件变量。Linux 正超时分支在等待时通过 PR_SET_TIMERSLACK 将 slack 设为 1 ns，返回后恢复。因此目标 shell 的 50000 ns 不能直接用于解释发送线程的等待数据。

在目标机运行 taskset -c 4 python3（PID 2083796），经 ctypes 调用 prctl(PR_SET_TIMERSLACK,1)，连续 5000 次以 clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME) 等到本次 monotonic_ns()+216960，再读取 monotonic_ns()。总耗时 1195265088 ns；过期量 p50/p95/p99/最大值分别为 12586/26295/74421/10981505 ns，含用户态采样开销。读取 cpu4/cpuidle/state*/usage 的前后差值为 WFI 5413、cpu-sleep 0。该对照中有唤醒延迟且没有进入深睡；真实 CLI 的调度延迟仍须在媒体负载下归因。未更改系统电源策略，本轮命令经标准输入执行，未生成测试文件。

## rk578 后的物理出口能力复核

在目标机执行 ip route get 192.168.96.122、tc -s qdisc show dev eth0、ethtool -i/-T/-l/-k eth0，并读取 /sys/kernel/debug/stmmaceth/eth0/dma_cap 和 /proc/config.gz。实际出流经 eth0、网关 192.168.130.254。st_gmac 驱动报告硬件当前启用 2 个 TX 通道；mq 的两个活动叶队列仍为 pfifo_fast，观察时均无 backlog。驱动报告 TBS、EST、IEEE 1588 高级时间戳和 hw-tc-offload 可用。运行内核 5.10.110-g1cf46ce40714-dirty 明确未配置 NET_SCH_ETF、NET_SCH_TAPRIO、NET_SCH_MQPRIO，内置 NET_SCH_FQ。硬件 TBS 标志与当前系统存在可用的 ETF 发送接口是两个独立条件。

本次只读检查没有改变队列。当前真实出口已有提前发送的反例。内置 fq 可用于后续单变量物理出口实验；已有单路 fq 验收仍使用用户态逐报定速，无法证明未来时间戳批量预提交在当前网卡满足完整间隔、取消和出线确认语义。对实际 eth0 改动会影响共享该队列的其他流量，须独立界定实验与恢复范围。

## rk579 隔离验证 mq 叶队列回退

在目标机同一内核的匿名网络命名空间内两次执行 unshare --net sh -eu，以 ip link add 创建双发送队列的 veth 对并启用。第一次进程 4028461，在 rk579a 安装 tc qdisc replace dev rk579a root handle 1: mq。起始两片叶均为 handle 0: 的 pfifo_fast。执行 tc qdisc replace dev rk579a parent 1:1 handle 10: fq，仅第一片变为 fq。接着执行 tc qdisc del dev rk579a parent 1:1 handle 10: 返回 0，但 tc qdisc show 只剩第二片叶，第一片原始 pfifo_fast 没有恢复。

第二次进程 4029587，在独立 qa/qb 对上重复安装 mq 和 fq 后，执行 tc qdisc replace dev qa parent 1:1 pfifo_fast。第一片恢复为三优先带、相同 priomap，但获分配 handle 8005:；再执行 tc qdisc replace dev qa root handle 1: mq 仍保留 8005:。两次 shell 均退出 0，已核对两个 PID 和临时设备均无残留。物理 eth0 始终为 mq 0: 加两片 pfifo_fast 0:。本试验证明只删除测试叶队列不能还原原配置；手动重建可还原所见的类型和优先级映射，不能据此宣称已还原隐式队列身份、累计计数或运行中队列内容。物理接口的无损回退尚未验证。

## rk580 复现隐式 mq 根队列的回退

目标机匿名网络命名空间 PID 4033772 的双队列 veth 即使设置 txqueuelen 1000，启用后也是 noqueue 0:；删除显式 mq 根队列会恢复 noqueue。改用同一内核的双队列 TAP：在 unshare --net python3 中打开 /dev/net/tun 两次，各以 TUNSETIFF 注册 mt580，标志为 IFF_TAP | IFF_NO_PI | IFF_MULTI_QUEUE。PID 4034796 将接口置为 up 后，tc qdisc show dev mt580 显示隐式 mq 0: 根与两片 pfifo_fast 0:，与 eth0 本次探测的队列类型、句柄及 priomap 一致。

在此 TAP 上依次执行 tc qdisc replace dev mt580 root handle 1: mq、tc qdisc replace dev mt580 parent 1:1 handle 10: fq，确认 fq 已挂载，再执行 tc qdisc del dev mt580 root。以相同 tc 命令比较实验前后输出，根和两片叶全部恢复，逐字符相等。回退对象是整个显式实验根，仅删除 fq 叶的结果见 rk579。此结果验证配置拓扑的恢复；已排队数据、队列计数和共享网卡业务连续性不在证明范围内。两次进程均退出 0，PID 与实验设备已清理。物理 eth0 全程仅查询，尚未在其上验证定时发送。
