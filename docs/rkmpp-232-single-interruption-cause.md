# .232 单源播放中断归因

2026-12-07，部署源码 bc0a5dda。生产复现、命令与 VLC 接收规格沿用[单源 Qt 记录](rkmpp-232-deployment-validation.md)。该次 FFmpeg 源自然结束在输出退役之后。10:22:41 的输出退役解释录像为何只有 8.189 秒，10:24:35 的无输入超时解释 CLI 何时退出。两者是不同事件。

## 生产链路复现与边界

本轮 Windows 正常窗口运行 `D:/VideoLAN/VLC/vlc.exe --intf qt --no-one-instance --no-qt-minimal-view --embedded-video --no-fullscreen --network-caching=1000 rtp://@:42870`，PID 37620。板端工作目录 /tmp/mt232-cause.6Cbhbf。源命令仍为部署记录中的 src 61030，CLI 和库未修改，输出 H.265 1080p30 CBR 6 Mbps。每轮记录 /proc/net/snmp，循环以 ss -uapnm 观察队列。原参数两组 CLI/源 PID 分别为 1582874/1582883、1584755/1584771，均先在 5000000 字节探测上限失败。探测上限扩大至 16000000 后，1587174/1587179 在 5 秒分析期限失败，回环 1589202/1589207 在出口时序规划失败。带发送源 SDP 的 fmtp 且恢复原探测上限时，1590951/1590994 仍在探测阶段失败。回环 1593020 为另一轮源，该轮 CLI 绑定冲突（errno 98）。这些运行没有覆盖有效的产品回环输出。

诊断进程 1592269 在 1590994 仍发流时接入，将原 CLI 的 --probe-size 改为 20000000、--analyze-duration-us 改为 15000000，另传 --video-rtp-fmtp，值取自 FFmpeg 的 a=fmtp:96 行。编码、发送与队列配置沿用原值。10:39:54.563 规划硬件转码，10:39:55.607 发送器记录 failed，10:39:56.103 唯一输出 retired。只用于复现发送失败。最后已提交序号 221，已排程至 225，would_block=1、writable_waits=1、deadline_misses=1、pressure_failures=0。每端点 SO_SNDBUF 申请 39162、读回 78324 字节；本次用户态队列最大 41 个报文、55596 线路字节。期间主机级 Udp.SndbufErrors 增加 1，不能单独用此计数归因到一个套接字。

## 单独验证 Linux UDP 背压

板端至接收机 192.168.110.204 的路由为 wlan0，板端 eth0 为 DOWN。无线驱动 rtl88x2cs，检查时信号 -67 dBm、协商发送速率 234 Mbps、节能开启。这些快照不能判定某一时刻的射频或驱动故障。独立对照使用 Python 标准 UDP socket，无项目发送器、编码或 VLC。Windows 与板内回环分别绑定 42888 并持续读取。发送器使用生产运行观测的 41 个报文突发上限，模拟每个数据报 1328 个 UDP 负载字节、按 1356 个线路字节与 50 Mbps 间隔提交。每组 24 次，组内每次突发后等待 80 ms。该对照不会逐包重放原始流量。板端执行的 Python 内容：

```python
import socket,time,select,fcntl,array,threading
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
s.bind(('127.0.0.1',42888))
def drain():
 while True: s.recv(65535)
threading.Thread(target=drain,daemon=True).start()
for cycle in range(2):
 for dst,request in ([('127.0.0.1',39162),('192.168.110.204',39162),('192.168.110.204',156648)] if not cycle else [('192.168.110.204',156648),('192.168.110.204',39162),('127.0.0.1',39162)]):
  u=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
  u.setsockopt(socket.SOL_SOCKET,socket.SO_SNDBUF,request); u.setblocking(False); p=select.poll(); p.register(u,select.POLLOUT)
  fails=[]; high=0; accepted=0
  for j in range(24):
   start=time.monotonic()
   for k in range(41):
    left=start+k*1356/6250000-time.monotonic()
    if left>0: time.sleep(left)
    try: u.sendto(bytes(1328),(dst,42888)); accepted+=1
    except BlockingIOError:
     v=array.array('i',[0]);fcntl.ioctl(u,0x5411,v,True)
     t=time.monotonic();ev=p.poll(100);fails.append((k,v[0],round(1000*(time.monotonic()-t),2),bool(ev)));break
    v=array.array('i',[0]);fcntl.ioctl(u,0x5411,v,True);high=max(high,v[0])
   time.sleep(.08)
  print(dst,u.getsockopt(socket.SOL_SOCKET,socket.SO_SNDBUF),accepted,high,len(fails),sorted(fails,key=lambda x:-x[2])[:2],flush=True);u.close()
```

| 路径 | 读回 SO_SNDBUF | 成功提交数据报数 | TIOCOUTQ 最高采样字节 | 遇 EAGAIN 的突发数 |
|---|---:|---:|---:|---:|
| 回环，第 1 组 | 78324 | 984 | 0 | 0 |
| WLAN，第 1 组 | 78324 | 984 | 2304 | 0 |
| WLAN，第 1 组 | 313296 | 984 | 2304 | 0 |
| WLAN，第 2 组 | 313296 | 984 | 152064 | 0 |
| WLAN，第 2 组 | 78324 | 116 | 78336 | 22 |
| 回环，第 2 组 | 78324 | 984 | 0 | 0 |

最差两次 EAGAIN 时 TIOCOUTQ=78336，poll(100 ms) 分别等待 100.61 和 100.56 ms 后仍无可写事件。表中成功提交数不是网卡交付数。大缓冲结果来自不同时刻，不能推导增大四倍便可保证交付或满足时延。

## 代码责任

Linux adapter 仅把 sendmmsg 的 EAGAIN/EWOULDBLOCK 转成 WouldBlock。随后针对同一套接字执行 poll(POLLOUT)，返回 0 才产生本次错误。毫秒等待向上取整。共享 MediaScheduledDatagramSenderNode 把这一超期传入 failTerminal，输出永久退役。Windows adapter 用 WSAEWOULDBLOCK 和 FD_WRITE，同样执行共享终止策略。没有本轮 Windows 发送端故障证据。

planner 的 socketPerEndpoint 使用线路字节率、驻留时间与突发量计算，并以平台读回值验证 SO_SNDBUF。Linux 对发送内存按 skb 占用计费；实验中的 1328 字节负载可对应 2304 字节队列增量。线路容量与内核内存不是等量预算。这是可定位的规划缺口。无线发送路径可在脱离项目代码时独立复现背压；一次背压演变为整路永久中断取决于共享代码策略。现有证据不能进一步区分驱动完成延迟、链路竞争或系统调度，也不能证明单改容量就能关闭问题。需要在保持原始截止时间与有界队列的条件下验证恢复策略，严禁把丢包记作按时发送。

[Linux 5.10 发送内存记账](https://github.com/torvalds/linux/blob/v5.10/net/core/sock.c) · [Linux poll 语义](https://man7.org/linux/man-pages/man2/poll.2.html)
