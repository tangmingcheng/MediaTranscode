# rk605 四源 H.264/HEVC RTP 转 720p30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP 重入提交计时

按 [rk593](realtime-composition-rk593-validation.md) 执行四条 FFmpeg 命令、独立 CLI、VLC 和监控，标识替换为 rk605。目标先 bash run.sh；原 CLI 收到第二轮源时执行 bash reentry.sh。仅在 CLI 命令前加 LD_PRELOAD="$PWD/probe.so"。runner 460943，源 460952/460953/34972/39384，CLI 460954，监控 460963，VLC 35404。四源自然退出 0。VLC 快照 01501 四格亮度标准差 17.09、17.08、22.49、17.06；03901 全幅亮度 [0,0]。重入 runner 476307，源 476308/476309/9028/23716。

CLI 重入自然退出 1。前一视频 AU 4294 为 295038 字节，前缀发布到协议提交合计 93.607845 ms。后一视频 AU 4295 为 222375 字节，从适配完成到复用写入的 steady ns 为 615275571185590–615275623878720，历时 52.693130 ms。其中完整落在窗口内的 sendmmsg 调用 141 次，墙钟耗时合计 7.082957 ms。从前一 AU 的 session_ready（615275523838345 ns）到后一 AU 的写入共含 235 次完整调用，合计 11.472912 ms。按窗口包含所有输出端点的调用，不能逐一归为视频报文。

最后一个完整批次为全局序号 120640–120724。进程共 120724 次 sendmmsg，发送节点提交 120724 个报文，最终全局序号 120724；保存的末 512 次调用均为 fd 246 且返回 1。按末 85 个成功调用配对，两边记录的首末完成时间差一致。服务 18.441600 ms、起发迟到 11.284641 ms、节点提交区间 5.593103 ms。其中 libc sendmmsg 调用 4.506623 ms，占提交区间 80.6%；调用外共 1.086480 ms，含探针计时和记账开销。起发迟到中首包占 4.101467 ms，其余 84 次等待超过目标时刻共 6.758795 ms。用户态包围 libc 的区间含被抢占时间，不代表内核 CPU 时间。

随后尾部准入 available_ns=146094147844、deadline_ns=146105918177，剩余 11.770333 ms，服务要求 19.047680 ms，差 7.277347 ms。本批即使消掉全部调用外提交耗时，也不足以单独补足缺口。该 AU 已提交前缀的协议提交到复用恢复仅 0.159253 ms。平均整机口径 CPU 19.209954%，峰值工作集 58912768 字节，encodedPacketsPushed=48036，末次 filtered_phase_ns=6803。按 rk602 同样的 silencedetect 命令检查接收录制，119.681519–142.919728 秒静音至尾。按 PID 清理重入源，目标源退出 255；VLC 经 RC 42120 quit。未通过重入验收。

临时探针编译命令 gcc -O2 -shared -fPIC probe.c -ldl -lpthread -o probe.so，退出后 python3 parse.py 核对。探针不写逐包实时日志。

```c
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdint.h>
#include <sys/socket.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>
static int (*send_real)(int,struct mmsghdr*,unsigned,int);
static pthread_once_t once=PTHREAD_ONCE_INIT;
static void resolve(void){send_real=dlsym(RTLD_NEXT,"sendmmsg");if(!send_real)abort();}
#include <errno.h>
struct obs {long long start,end; int fd,ret;};
static struct obs recent[512];
static unsigned cursor;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static long long ns(struct timespec t){return (long long)t.tv_sec*1000000000+t.tv_nsec;}
int sendmmsg(int fd,struct mmsghdr *msg,unsigned n,int flags){
 pthread_once(&once,resolve);struct timespec a,b;
 clock_gettime(CLOCK_MONOTONIC,&a);int r=send_real(fd,msg,n,flags);int e=errno;clock_gettime(CLOCK_MONOTONIC,&b);
 pthread_mutex_lock(&lock);recent[cursor++%512]=(struct obs){ns(a),ns(b),fd,r};pthread_mutex_unlock(&lock);errno=e;return r;
}
__attribute__((destructor)) static void finish(void){
 for(unsigned i=cursor>512?cursor-512:0;i<cursor;i++){struct obs v=recent[i%512];fprintf(stderr,"rk605_send %u %lld %lld %d %d\n",i,v.start,v.end,v.fd,v.ret);}
}
```

```python
import re
rows=[]
for l in open('cli-error.log', errors='replace'):
    if l.startswith('rk605_send '):
        rows.append(list(map(int,l.split()[1:])))
batches={}
for l in open('cli.log',errors='replace'):
    if 'datagram_batch_trace stage=' in l:
        fields=dict(re.findall(r'(\w+)=([^ ]+)',l.strip()))
        batches[fields['stage']]=fields
    if 'scheduled_datagram_sender stage=' in l and 'committed_datagrams=' in l:
        summary=dict(re.findall(r'(\w+)=([^ ]+)',l.strip()))
print('last_call_index',rows[-1][0], 'committed',summary['committed_datagrams'],'last_sequence',summary.get('last_submitted_sequence'))
print('tail_count',len(rows),'returns',sorted(set(r[4] for r in rows)), 'fds',sorted(set(r[3] for r in rows)))
for stage,b in batches.items():
    n=int(b['accounted_submissions'])
    if not n: continue
    first,last=map(int,[b['first_sequence'],b['last_accounted_sequence']])
    sel=[r for r in rows if first<=r[0]+1<=last]
    if len(sel)!=n or last-first+1!=n: continue
    elapsed=sum(r[2]-r[1] for r in sel)
    outer=int(b['total_submit_interval_ns'])
    start,end=map(int,[b['first_submitted_master_ns'],b['last_submitted_master_ns']])
    print(stage,first,last,n,'libc_ns',elapsed,'outer_ns',outer,'outside_ns',outer-elapsed,'completion_span_diff_ns',(end-start)-(sel[-1][2]-sel[0][2]), 'service_ns',b['total_service_ns'],'late_ns',b['total_start_lateness_ns'])
```
