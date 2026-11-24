# rk615 四源 H.264/HEVC RTP 至 H.264 720p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 的发送计时

按 [rk613](realtime-composition-rk613-validation.md) 的源、独立 CLI、监控及 VLC 命令，运行号改用 rk615。目标执行 bash run.sh、bash reentry.sh。依照 [rk605](realtime-composition-rk605-validation.md) 用 gcc -O2 -Wall -Wextra -Werror -shared -fPIC probe.c -ldl -lpthread -o probe.so，仅在 CLI 前设置 LD_PRELOAD="$PWD/probe.so"。本轮探针完整内容附后。诊断会增加取时开销。

目标 runner 2746744、源 2746747/2746748、CLI 2746749、监控 2746751，Windows 源 19416/24112，VLC 37092。首轮四源自然退出 0。第 301 帧四格亮度标准差 17.45/17.46/23.90/17.42，第 3601 帧全黑。重入 runner 2757763，目标源 2757764/2757765，Windows 源 35628/34652。CLI 自然退出 1。清理重入源退出 255/255/-1/-1；VLC 经 RC 42120 quit。ffmpeg 对接收录制执行 -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL：117.691542 秒至录制末尾 138.212268 秒静音。workerErrors=2，整机平均 CPU 19.655912%，峰值工作集 76824576 字节，末次滤后相位 18142 ns。未证实重入恢复。

首错在发送节点 102。序号 120750 的 not_before_ns=144165303935，deadline_ns=144165342026，仅隔 38.091 µs；observed_at_ns=144165372229，检查已晚 30.203 µs。末次 libc 调用下标 120748，对应成功报文 120749。序号 120750 在提交前被拒绝。上一轮 rk613 的复用器首错及其 46.384 ms 窗口未在本轮复现。

活动批次中序号 120706–120749 共 44 次提交。按调用下标加一配对，探针首末完成时差 20.702791 ms，节点首末时差 20.702208 ms（相差 583 ns）。44 个调用墙钟合计 3.242504 ms；包围它们的线程 CPU 时段合计 3.364370 ms，后者包含额外取时开销。节点提交区间合计 4.529358 ms，计划服务 9.546240 ms，起发迟到合计 7.678894 ms；43 次等待调用墙钟合计 14.308785 ms，单次最长 2.688329 ms。等待包含计划内节拍，与迟到指标重叠。现有计时只支持把排查重点放在连续报文的起发余量和等待，无法把全部迟到归给操作系统调度。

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
struct obs {long long start,end,cpu; int fd,ret;};
static struct obs recent[512];
static unsigned cursor;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static long long ns(struct timespec t){return (long long)t.tv_sec*1000000000+t.tv_nsec;}
int sendmmsg(int fd,struct mmsghdr *msg,unsigned n,int flags){
 pthread_once(&once,resolve);struct timespec a,b,c,d; clock_gettime(CLOCK_THREAD_CPUTIME_ID,&c);
 clock_gettime(CLOCK_MONOTONIC,&a);int r=send_real(fd,msg,n,flags);int e=errno;clock_gettime(CLOCK_MONOTONIC,&b);clock_gettime(CLOCK_THREAD_CPUTIME_ID,&d);
 pthread_mutex_lock(&lock);recent[cursor++%512]=(struct obs){ns(a),ns(b),ns(d)-ns(c),fd,r};pthread_mutex_unlock(&lock);errno=e;return r;
}
__attribute__((destructor)) static void finish(void){
 for(unsigned i=cursor>512?cursor-512:0;i<cursor;i++){struct obs v=recent[i%512];fprintf(stderr,"rk615_send %u %lld %lld %d %d %lld\n",i,v.start,v.end,v.fd,v.ret,v.cpu);}
}
```
