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

## rk581 已入核的未来报文能否通过关闭 socket 撤销

目标机同一内核运行 unshare --net python3，PID 4038819，仅在匿名命名空间执行 ip link set lo up 和 tc qdisc replace dev lo root fq。单个 UDP 接收 socket 绑定回环临时端口。逐次新建发送 socket，以 SOL_SOCKET/SO_TXTIME 配置 CLOCK_MONOTONIC、flags=0，并通过 sendmsg 的 SCM_TXTIME 传入 monotonic_ns()+200000000，发送 5 字节 rk581。每轮先接收再进入下一轮，接收超时 1 秒。对照保留发送 socket；后两轮在 sendmsg 返回后立即 close 再接收。

三次 sendmsg 均接受 5 字节。对照包在目标时间后 144929 ns 被用户态读到。后两轮在 close 返回时距目标各有 199901124、199944582 ns，接收端仍分别在目标后 63011、125804 ns 读到完整包。fq 统计发送 3、节流 3、丢弃 0、最终 backlog 0。该时差为用户态接收观测，不能作为物理发送精度。进程自然退出 0，匿名命名空间已回收，物理 eth0 配置未动。

MediaDatagramTransmitSession::close 取消尚待重试的预留、结算观测后关闭端口；已成功提交的报文与待重试工作属于不同状态。本试验排除了“关闭发送 socket 即撤销所有已入核未来报文”的假设。在完整生产 DAG 支持提前提交之前，需要能够证明已接受工作的排空或撤销边界，再允许输出代次交接。改变物理网卡排队方式本身不能提供这一证明。

## rk582 区分入队事件与软件发送确认

匿名命名空间（PID 4043465）执行 ip link set lo up、tc qdisc replace dev lo root fq。一个 UDP socket 打开 SO_TXTIME(CLOCK_MONOTONIC) 和 SO_TIMESTAMPING(TX_SOFTWARE | SOFTWARE | OPT_ID | TX_SCHED | OPT_TSONLY)，连续 sendmsg 三个单字节报文，SCM_TXTIME 分别取单调时钟当前值加 150、160、170 ms。poll(POLLERR) 后 recvmsg(MSG_ERRQUEUE) 读取 sock_extended_err。三个 ID 的 ee_origin=4、ee_errno=42；ee_info=1 的 SCHED 通知在第一目标前约 149 ms 全部可读，ee_info=0 的 SND 通知分别在第一目标后 616、10453、20596 µs 被读取。相应回环接收读数为 1364、10748、21035 µs。这里比较同机读取时刻，未将软件事件等同于物理出线。fq 节流 3、发送 3、丢弃 0，进程自然退出 0。

物理 eth0 保持 mq/pfifo_fast。PID 4045806 对 192.168.96.122:62029 用相同时间戳标志 sendto 三个带序号的 UDP 报文，无未来时间戳。按 ee_data 配对，SCHED 至 SND 的内核软件时间戳差分别为 13417、2041、1750 ns。Windows UdpClient.Receive 的首次监听超时，未证实该轮用户态收包。复核进程 4049531 发送 rk582b-0/1/2，获得相同的三对通知。在 Windows 以 rk532 的同一接口执行 dumpcap -f 'udp and src host 192.168.130.229 and dst port 62029' -c 3 -a duration:55 -w out/acceptance/rk582-confirm.pcapng，捕获 3、丢弃 0。tshark -r out/acceptance/rk582-confirm.pcapng -T fields -e ip.src -e ip.dst -e udp.payload 核对载荷、顺序和地址均匹配。两台机器间没有比较时钟。

当前 MediaLinuxDatagramTransmitPort 对软件发送观测检查 SCM_TSTAMP_SND 与报文 ID；诊断额外启用的 SCHED 仅用来对照。回环已证实仅收到 SCHED 时未来报文仍可待发，物理出口已证实可取得 SND。把此能力用于输出代次交接，仍需要覆盖所有提前提交报文，并处理缺失、异步错误及原截止时间；当前实测没有证明物理 eth0 上的未来报文间隔。实验未修改物理网卡配置。

## rk627 物理 eth0 现有队列提前发送对照

目标接口仍是 mq 加两片 pfifo_fast。诊断 socket 配置 SO_TXTIME（CLOCK_MONOTONIC、REPORT_ERRORS）以及硬件发送时间戳、OPT_ID、OPT_TSONLY；指定第一包 120 ms 后起发，后两包各晚 20 ms，发送 rk627-0/1/2 到 T-ROG UDP 64943。Windows 使用 UdpClient 在该端口接收三次并关闭，实收三个载荷，顺序一致。该轮只在字典中看到一个 ID，因此另运行一次输出每条原始通知。

复核轮取到三个硬件 SND 通知，ee_data 均为 0；PHC 同秒内纳秒部分为 248189296、248200096、248216096，间隔分别为 10.8、16.0 µs。三个通知在第一个请求起发时刻前至少 119.54 ms 已全部可读。因此即使不依赖逐包 ID 关联，也能确认当前物理出口没有执行本轮未来起发时间。此处重复 ID 的适用范围限于本次选项组合和目标机，尚未定位其原因。每轮临时开启的网卡时间戳均恢复并读回 0/0/0，无抓包、录制或临时文件。此次诊断没有运行四源 CLI。

```python
import socket,fcntl,ctypes as c,struct,time
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);h=(c.c_int*3)();b=c.create_string_buffer(40);b.value=b'eth0';c.c_void_p.from_buffer(b,16).value=c.addressof(h)
def cfg(cmd):fcntl.ioctl(s,cmd,b)
cfg(0x89b1);old=tuple(h);assert old==(0,0,0)
try:
 h[1]=1;cfg(0x89b0);s.setsockopt(1,37,1|64|128|2048);s.setsockopt(1,61,struct.pack('iI',time.CLOCK_MONOTONIC,2))
 target=time.monotonic_ns()+120000000;got={}
 for i in range(3):
  s.sendmsg([('rk627-%d'%i).encode()],[(1,61,struct.pack('Q',target+i*20000000))],0,('192.168.96.122',64943))
 end=time.monotonic()+.5
 while time.monotonic()<end and len(got)<3:
  try: _,anc,fl,_=s.recvmsg(8,512,socket.MSG_ERRQUEUE|socket.MSG_DONTWAIT)
  except BlockingIOError:time.sleep(.0002);continue
  e=t=None
  for l,k,v in anc:
   if (l,k)==(0,11):e=struct.unpack('=IBBBBII',v[:16])
   if (l,k)==(1,37):t=struct.unpack('6q',v[:48])
  print("notification",e,t,"read offset ns",time.monotonic_ns()-target)
  if e and t and e[0]==42 and e[1]==4 and e[5]==0 and (t[4] or t[5]):got[e[6]]=(t[4]*10**9+t[5],time.monotonic_ns()-target)
 print('by id (PHC ns, notification read relative to first requested launch ns)',got)
 if len(got)==3:print('actual gaps ns',*[got[i][0]-got[i-1][0] for i in (1,2)])
finally:
 h[:]=old;cfg(0x89b0);cfg(0x89b1);print('restored',tuple(h));s.close()
```

## rk628 隔离 fq 经物理出口的实测

目标 eth0 实际路由经网关 192.168.130.254；只在新建 ipvlan L2 子接口 mt628 上运行 ip link set dev mt628 txqueuelen 100 up 和 tc qdisc replace dev mt628 root fq。AF_PACKET 诊断 socket 绑定子接口，使用真实源地址、出口 MAC 和网关 MAC 构造三份 UDP 载荷，请求自 150 ms 后起每隔 30 ms 发送。目标执行的诊断如下。

```python
import socket,struct,time
s=socket.socket(socket.AF_PACKET,socket.SOCK_RAW,socket.htons(0x0800));s.bind(('mt628',0))
s.setsockopt(1,61,struct.pack('iI',time.CLOCK_MONOTONIC,2))
mac=bytes.fromhex('74eacbbadc73b668dd159ef00800')
src=socket.inet_aton('192.168.130.229');dst=socket.inet_aton('192.168.96.122')
target=time.monotonic_ns()+150000000
for i in range(3):
 p=('rk628-%d'%i).encode();udp=struct.pack('!HHHH',64942,64943,8+len(p),0)+p
 h=struct.pack('!BBHHHBBH4s4s',69,0,20+len(udp),628+i,0,64,17,0,src,dst)
 x=sum(struct.unpack('!10H',h));x=(x&65535)+(x>>16);x=(x&65535)+(x>>16)
 frame=mac+h[:10]+struct.pack('!H',65535-x)+h[12:]+udp
 print(s.sendmsg([frame],[(1,61,struct.pack('Q',target+i*30000000))]),time.monotonic_ns()-target)
time.sleep(.35);s.close()
```

Windows UdpClient 收到 rk628-0/1/2，用户态计时不稳定。重复同一目标命令，在以太网用本页 dumpcap 接口执行 -f 'udp and src host 192.168.130.229 and dst port 64943' -c 3 -a duration:50，以 tshark -T fields -e frame.time_relative -e udp.payload 核对。三包提交时均早于第一目标至少 149.828 ms，子接口 fq 统计 throttled 3。接收端抓到 3 包、丢弃 0，相对时间为 0、29.8604、59.8764 ms，载荷次序正确。由此确认目标可借独立 fq 子接口经物理网卡形成预期的报文间隔。尚无两机同步时钟证据，不判断绝对到达时刻。

另用生产同类的 AF_INET UDP 做路径对照，拟以 SO_BINDTODEVICE 绑定子接口，用专属路由表和 oif 规则选择路由。目标报告 RTNETLINK Operation not supported，普通 ip rule show 同样失败。此轮在实际发送前中止，40 秒抓包为 0。未证明普通 UDP 能走通该配置。各次子接口均经 trap 删除，已核实 eth0 仍用原 mq/pfifo_fast 拓扑。无四源媒体验收。

## rk629 普通 UDP 绑定隔离 fq 出口

复用 rk628 临时子接口、网关邻居和抓包过滤。取消独立路由表与 oif 规则，在主表执行 ip route add default via 192.168.130.254 dev mt628 onlink metric 65530 src 192.168.130.229。无接口约束的 ip route get 192.168.96.122 仍选择 eth0；带 oif mt628 的查询选择子接口。AF_INET/SOCK_DGRAM 以 SO_BINDTODEVICE 绑定 mt628，绑定原源地址，设置 SO_TXTIME(CLOCK_MONOTONIC, REPORT_ERRORS)，通过 sendmsg 的 SCM_TXTIME 传各报时刻。首轮三份 rk628udp-0/1/2 载荷在第一目标前至少 149.834 ms 全部提交。Windows dumpcap 捕获 3 包、丢弃 0，tshark 核对载荷顺序，相对时间 0、29.9783、59.8727 ms，fq throttled 3。

再发送 64 份 1316 字节 UDP 载荷（前两字节为网络序编号 0–63），第一目标在 150 ms 后，每报计划间隔 216960 ns。最后提交比第一目标早 149.136069 ms。fq throttled 64。Windows 以同接口执行 dumpcap -f 'udp and src host 192.168.130.229 and dst port 64943' -c 64 -a duration:45，捕获 64、丢弃 0；tshark -T fields -e frame.time_relative -e udp.payload 核对 64 个编号连续。63 段总跨度 13.480900 ms（计划 13.668480 ms），接收端间隔最小/中位/最大为 1.1/211.3/409.3 µs。接收端观测存在聚集，不能作为发送端线速突发门禁通过证据。两轮结束后均核实子接口已删除。此次仅证明普通 UDP 出口可以按未来时间执行节流，未验证生产 DAG 批量预提交、代次切换或四源重入。

## rk630 子接口与父接口的发送侧观测

沿用 rk629 的普通 UDP、隔离 fq、64 报和计划间隔。载荷末八字节为 R630 加网络序索引。在物理 eth0 临时启用硬件发送时间戳，发送 socket 请求 TX_HARDWARE、RAW_HARDWARE、OPT_ID，并通过完整回显载荷校验索引。首次未得到可关联的非零硬件时间槽。再加 TX_SOFTWARE、SOFTWARE、OPT_TX_SWHW，收到 128 条通知，仍无可用硬件时间槽。最初四条的载荷索引依次为 0/1/0/1，均只在软件时间槽有值，且两组秒数明显属于不同时间域。不能将第二组认作物理发出时刻。两次硬件配置均读回恢复 0/0/0。

另轮在物理父接口用 AF_PACKET/SOCK_RAW 加 SO_TIMESTAMPNS 接收 PACKET_OUTGOING，按长度和载荷索引匹配，取得连续 64 报。63 段跨度 13.648774 ms，间隔最小/中位/最大 157.502/217.003/275.922 µs；相对于计划，所有连续区间最大的时间压缩为 59.866 µs。这说明父接口的软件观测点已经有间隔抖动；不是物理出线记录，也未与 rk629 的接收样本逐包配对。每轮 trap 删除子接口，均确认已不存在。未运行媒体 CLI。

```python
import socket,time,struct,statistics
tap=socket.socket(socket.AF_PACKET,socket.SOCK_RAW,socket.htons(3));tap.bind(('eth0',0));tap.setsockopt(1,35,1);tap.settimeout(1)
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.setsockopt(1,25,b'mt628\0');s.bind(('192.168.130.229',0));s.setsockopt(1,61,struct.pack('iI',time.CLOCK_MONOTONIC,2))
target=time.monotonic_ns()+150000000
for i in range(64):s.sendmsg([bytes(1308)+b'R630'+struct.pack('!I',i)],[(1,61,struct.pack('Q',target+i*216960))],0,('192.168.96.122',64943))
st={};end=time.monotonic()+1
while len(st)<64 and time.monotonic()<end:
 try:d,a,fl,addr=tap.recvmsg(2048,128)
 except socket.timeout:break
 if addr[2]!=4 or len(d)!=1358 or d[-8:-4]!=b'R630':continue
 for l,k,b in a:
  if (l,k)==(1,35):
   sec,ns=struct.unpack('qq',b);st[int.from_bytes(d[-4:],'big')]=sec*10**9+ns
print('parent TX samples',len(st))
if len(st)==64:
 g=[st[i]-st[i-1] for i in range(1,64)];print('ns gaps min median max total',min(g),statistics.median(g),max(g),sum(g),'worst compression ns',max((j-i)*216960-(st[j]-st[i]) for i in range(64) for j in range(i,64)))
tap.close();s.close()
```

## rk631 按生产报文长度核对 fq 的服务曲线

rk629/rk630 的 UDP 载荷为 1316 字节。生产单个满载 IPv4 报文按 1316 字节 TS、12 字节 RTP、8 字节 UDP 和 20 字节 IPv4 计入 1356 字节。本轮仍使用诊断载荷，将 rk630 脚本的填充长度改为 1320 字节，使 UDP 载荷为 1328 字节，在 eth0 匹配 1370 字节以太帧。沿用其余命令及 216960 ns 间隔。以父接口软件时间戳遍历每个闭区间 [i,j]，取 (j-i+1)×1356−(t[j]−t[i])×6250000/10⁹ 的最大值。

64 报全部关联，63 个间隔最小/中位/最大为 204.170/217.003/222.837 µs，总跨度 13.656649 ms。实测峰值为 1441.1375 字节，比一报预算多 85.1375 字节。仅以 fq 的未来时间能力，无法把该发包路径认定为满足一报突发上限。此项为父接口软件证据，未取得物理出线时间。

在隔离子接口另试 tc qdisc replace dev mt628 root handle 1: tbf rate 50mbit burst 1370 limit 87680，目标返回 Specified qdisc kind is unknown，未执行后续子队列添加。/proc/config.gz 确认 CONFIG_NET_SCH_TBF、CBS、ETF 均未启用，FQ 内建。临时子接口已删除。无抓包文件和媒体运行。

## rk632 既有 HTB 的对照

/proc/config.gz 确认目标内建 HTB、FQ、CAKE。ethtool -k eth0 显示 hw-tc-offload: on；两个物理 TX 队列的 tx_maxrate 均读回 0。没有证据表明部署正在使用硬件限速。

复用 rk631 的物理父接口观测脚本、临时子接口、默认路由约束与 64 报负载。替换队列配置为 tc qdisc replace dev mt628 root handle 1: htb default 1、tc class add dev mt628 parent 1: classid 1:1 htb rate 50mbit ceil 50mbit burst 1 cburst 1 quantum 1370、tc qdisc add dev mt628 parent 1:1 handle 10: fq。对照一次，峰值为 1377.600 字节；最短间隔 213.504 µs。

仅在 HTB class 命令增加 overhead 24，按以太网帧之外的前导码/SFD、FCS 和帧间隙计费。相同配置连续运行三轮，每轮都是 64 报全部采得；峰值依次为 1356.000、1356.000、1452.34375 字节；最短间隔分别为 224.295、218.753、201.545 µs。目标 class 读回 overhead 24；HTB 显示 dropped 0。第三轮仍超出单报预算 96.34375 字节，两次通过的窄样本不能证明守住边界。该软件队列组合不作为四源修复。实验结束已核实隔离子接口删除；未修改物理队列、运行媒体或产生抓包。

## RK660 后的硬件定时发送能力核查

目标 192.168.130.229 的出口是 eth0。只读查询 cat /sys/kernel/debug/stmmaceth/eth0/dma_cap 得到 EST=Y、TBS=Y；/proc/kallsyms 包含 dwmac4_set_tbs、dwmac4_enable_tbs、tc_setup_etf。ethtool -T eth0 报告硬件发送时间戳和 PTP Hardware Clock 0。前两项将定时发送候选定位到具体硬件及驱动，时间戳能力本身仅用于观测。

运行内核 uname -r 为 5.10.110-g1cf46ce40714-dirty，/proc/config.gz 中 NET_SCH_ETF、NET_SCH_MQPRIO 和 NET_SCH_TAPRIO 均未启用，匹配的模块目录内未找到 ETF。/lib/modules/$(uname -r)/build 指向 /usr/src/linux-headers-5.10.110-i0，其 include/generated/utsrelease.h 给出 5.10.110-i0。该目录不足以证明模块 ABI 匹配。eth1 当时为 down。未加载模块、替换物理出口队列或运行媒体。

若使用硬件发包时间，需匹配运行内核的 ETF、验证所选 TX 队列接受 offload，并证明发送时钟与网卡时钟的关系。在这些条件成立后才能用实际出线间距、迟包错误及跨批截止验证批量预提交。当前应用提交 SCM_TXTIME 的单调时钟路径也须核对 ETF 接受的时钟域。[iproute2 ETF 文档](https://man7.org/linux/man-pages/man8/tc-etf.8.html)
