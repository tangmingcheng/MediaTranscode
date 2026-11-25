# RK672 四源 4K30 发送线程唤醒至切入 CPU 的关联实测

沿用 [RK671](realtime-composition-rk671-validation.md) 四源 FFmpeg、CLI、VLC 命令及 RK593 的目标脚本，将编号改为 rk672。84efdedd 媒体代码，H.264/H.264/H.264+AAC/HEVC RTP 至 3840×2160p30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP，50 Mbps、100 ms。先运行 python3 trace.py >trace.log 2>&1 &，再运行 setsid nohup bash run.sh </dev/null >runner.log 2>&1 &。采集进程 1721356、启动命令 1721362、目标源 1721368/1721369、CLI 1721370、常规监控 1721372，Windows 源 19908/16484、VLC 6828。

发送线程 1722085，8 核共 16 个私有事件 fd，保留 1070 条记录，报告 PERF_RECORD_LOST 为 0。活动批次从序号 264 开始，48 个成功报服务 10.414080 ms、起发迟到 2.228348 ms、提交区间 1.262645 ms。最大起发迟到为序号 288 的 533.218 µs。同次等待 API 从 790343836216419 到 790343836947931 steady ns。线程在 790343836223419 切出，790343836438381 被唤醒，790343836942389 切入 CPU 2。已唤醒至获得 CPU 为 504.008 µs，约占该报起发迟到的 94.5%。切入时前一任务为常规监控 PID 1721372；事件仅过滤涉及发送线程的切换，不能据此把整个 504 µs 归给监控进程。本轮没有采集定时器到期事件。

首视频 AU 为 401861 B。序号 312 的预约冲突 129.562 µs，CLI 自行退出 1。序号 288 的排队时长大于最终预约缺口，但这不能证明消除一次等待即可使整轮通过。workerErrors=2，短程进程平均整机 CPU 29.687500%，峰值工作集 56586240 B，末次 filtered_phase_ns=2268。VLC 经 RC quit，录制 0 字节，无音画或重入验收。本轮运行未创建项目外跟踪实例。

## 临时采集脚本

```python
import os,time,pathlib,struct,mmap,fcntl,re,ctypes as C,collections
P=pathlib.Path
lib=C.CDLL(None,use_errno=True)
atomic=C.CDLL('libatomic.so.1')
ld=getattr(atomic,'__atomic_load_8'); ld.argtypes=[C.c_void_p,C.c_int];ld.restype=C.c_uint64
st=getattr(atomic,'__atomic_store_8');st.argtypes=[C.c_void_p,C.c_uint64,C.c_int]
stop=time.monotonic()+160
while not P('pids.txt').exists() and time.monotonic()<stop:time.sleep(.01)
cli=int(re.search(r'CLI=(\d+)',P('pids.txt').read_text())[1])
tasks=P('/proc/%d/task'%cli)
while tasks.exists() and time.monotonic()<stop:
    tid=None
    for p in tasks.glob('*/comm'):
        try:
            if p.read_text().strip()=='mt-n102':tid=int(p.parent.name);break
        except FileNotFoundError:pass
    if tid:break
    time.sleep(.01)
if not tid:raise RuntimeError('sender not found')
rings=[];lost=0;rows=collections.deque(maxlen=200000)
for name,fields,filt in [('sched_wakeup',['pid'],'pid == %d'%tid),('sched_switch',['prev_pid','next_pid'],'prev_pid == %d || next_pid == %d'%(tid,tid))]:
    d=P('/sys/kernel/tracing/events/sched')/name
    fmt=(d/'format').read_text()
    offsets=[int(re.search(r'\b'+f+r';\s*offset:(\d+);\s*size:4;',fmt)[1]) for f in fields]
    for cpu in sorted(os.sched_getaffinity(0)):
        a=C.create_string_buffer(112)
        struct.pack_into('=IIQQQ',a,0,2,112,int((d/'id').read_text()),1,(1<<2)|(1<<10))
        struct.pack_into('=Q',a,40,1|(1<<25));struct.pack_into('=i',a,92,1)
        fd=lib.syscall(241,C.byref(a),-1,cpu,-1,8)
        if fd<0:raise OSError(C.get_errno(),'perf_event_open')
        fcntl.ioctl(fd,0x40082406,filt.encode()+b'\0')
        m=mmap.mmap(fd,17*mmap.PAGESIZE,flags=mmap.MAP_SHARED,prot=mmap.PROT_READ|mmap.PROT_WRITE)
        base=C.addressof(C.c_char.from_buffer(m));off,size=struct.unpack_from('=QQ',m,1040)
        rings.append((fd,m,base,off,size,name,cpu,offsets))
for fd,*_ in rings:fcntl.ioctl(fd,0x2400,0)
print('tid',tid,'rings',len(rings),flush=True)
while True:
    done=not (tasks/str(tid)).exists() or time.monotonic()>stop
    if done:
        for fd,*_ in rings:fcntl.ioctl(fd,0x2401,0)
    for fd,m,base,off,size,name,cpu,offsets in rings:
        head=ld(base+1024,2);tail=ld(base+1032,0)
        pos=tail%size;n=head-tail;k=min(n,size-pos)
        data=m[off+pos:off+pos+k]+m[off:off+n-k];i=0
        while i<n:
            typ,_,length=struct.unpack_from('=IHH',data,i)
            if length<8 or i+length>n:raise ValueError('invalid record')
            if typ==9:
                ns=struct.unpack_from('=Q',data,i+8)[0]
                ids=[struct.unpack_from('=i',data,i+20+x)[0] for x in offsets]
                rows.append((ns,cpu,name,*ids))
            if typ==2:lost+=struct.unpack_from('=Q',data,i+16)[0]
            i+=length
        st(base+1032,head,3)
    if done:break
    time.sleep(.025)
for fd,m,*_ in rings:m.close();os.close(fd)
print('lost',lost,'retained',len(rows),flush=True)
with open('sched.tsv','w') as out:
    for row in sorted(rows):print(*row,file=out)
```
