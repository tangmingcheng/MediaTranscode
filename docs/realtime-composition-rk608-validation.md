# rk608 四源 H.264/HEVC RTP 转 720p30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP 维护时序诊断

首轮四源、CLI、VLC、监控使用 [rk593 命令](realtime-composition-rk593-validation.md)，运行标识改为 rk608。执行 bash run.sh；第二轮 bash reentry.sh 及 Windows 两路 FFmpeg 沿用相同源命令，仅日志前缀改为 reentry。CLI SHA-256 为 42875c47083e898cd3941971609fb5bae728e6a25dda4fe8c122b508085c882a。目标 runner 2474440、两源 2474442/2474443、CLI 2474444、监控 2474446；Windows 源 4472/7664。重入 runner 2485427、目标源 2485432/2485433、Windows 源 3884/28744。两轮八个源全部自然退出 0，CLI 在第二次全失源后仍运行。观测结束向 CLI 发 TERM，退出 0。workerErrors=0，encodedPacketsPushed=97990，平均整机口径 CPU 18.642730%，峰值工作集 56348672 字节，末次 filtered_phase_ns=13605。

VLC PID 29096。普通权限进程查询未显示 VLC，误判其退出，按同命令另启动 PID 12264/27548，日志和录制分别改用 receiver2/receiver3 前缀，第三次额外等待进程。随后在与启动相同的权限下确认三个 PID 均存活，清理两个重复进程，结束时经 RC 42120 quit 并核对原 PID。三份录制均为零字节，无 VLC 快照，无法验证黑场、选定音频或恢复后画面，本轮不记为发布验收通过。

FileMux 节点 96、TID 2474941。第 42 秒附近执行 python3 probe.py 2474444 2474941 >events.log 2>probe.err，探针 PID 2477889；CLI 退出后探针自行关闭。线程级 uprobe 采到 18394 次 AU 入口和 6293 对维护组开始/完成，未记录丢样事件或解析错误。按 perf 样本时间排序，同一 schedule 对象 546736432872 上视频 AU 的 TS 载荷为 184992 字节，emit=144795109814 ns，dispatch=144895109814 ns。下一 AU 进入之前先完成 376 字节两报维护组，notBefore=144828443146 ns，再完成 188 字节一报维护组，notBefore=144828445994 ns。后者比本 AU 的 emit 晚 33.336180 ms。这是同轮真实维护组推进时间线的样本；未复现 rk607 的发送截止错误，不能把该轮事件直接归给 rk607 的特定失败报文。探针改变运行负载。

临时探针脚本如下，偏移仅对应上述哈希的目标 CLI。

```python
import ctypes as c, mmap, os, struct, sys, fcntl, time
from pathlib import Path
pid,tid=map(int,sys.argv[1:])
assert Path('/proc/%d/task/%d/comm'%(pid,tid)).read_text().strip()=='mt-n96'
lib=c.CDLL(None,use_errno=True)
name=c.create_string_buffer(os.fsencode(Path('/proc/%d/exe'%pid).resolve()))
kind=int(Path('/sys/bus/event_source/devices/uprobe/type').read_text())
rings=[]
try:
    for label,offset in [('au',0x8e2080),('maintenance',0x8e42d4),('done',0x8e4890)]:
        a=c.create_string_buffer(112)
        struct.pack_into('=II',a,0,kind,112)
        struct.pack_into('=QQQ',a,16,1,(1<<2)|(1<<12),0)
        struct.pack_into('=Q',a,40,1)
        struct.pack_into('=QQ',a,56,c.addressof(name),offset)
        struct.pack_into('=Q',a,80,0x3f)
        fd=lib.syscall(241,c.byref(a),tid,-1,-1,8)
        if fd<0: raise OSError(c.get_errno(),os.strerror(c.get_errno()))
        ring=mmap.mmap(fd,mmap.PAGESIZE*65,flags=mmap.MAP_SHARED,prot=mmap.PROT_READ|mmap.PROT_WRITE)
        rings.append((label,fd,ring))
        fcntl.ioctl(fd,0x2400,0)
    while True:
        alive=os.path.exists('/proc/%d/task/%d'%(pid,tid))
        for label,fd,r in rings:
            head,tail,start,size=struct.unpack_from('=QQQQ',r,1024)
            assert head-tail<=size
            pos=tail%size
            n=head-tail
            raw=r[start+pos:start+min(size,pos+n)]+r[start:start+max(0,pos+n-size)]
            i=0
            while i<len(raw):
                typ,_,length=struct.unpack_from('=IHH',raw,i)
                assert length>=8 and i+length<=len(raw)
                if typ==9:
                    tm,abi,*regs=struct.unpack_from('=8Q',raw,i+8)
                    assert abi==2
                    print(label,tm,*regs)
                else: print('event',label,typ,raw[i+8:i+length].hex())
                i+=length
            struct.pack_into('=Q',r,1032,head)
        sys.stdout.flush()
        if not alive: break
        time.sleep(.05)
finally:
    for _,fd,r in rings: r.close(); os.close(fd)
```
