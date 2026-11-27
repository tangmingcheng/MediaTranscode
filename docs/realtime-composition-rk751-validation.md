# RK751 四源 4K30 代际锁实机采样

使用 [RK749 的完整命令](realtime-composition-rk749-validation.md)，标识替换为 rk751，CLI 增加 LD_PRELOAD="$PWD/probe.so"。目标机 CLI 664065，源 664063/664064，监控 664067/664068，本机源 24300/5884、VLC 7140。探针以 gcc -O2 -fPIC -shared probe.c -ldl -pthread -o probe.so 编译。objdump 在本次非 PIE 产物核实 reserveOutputCommit 的 pthread_mutex_lock 返回地址为 0x916f0c，进程映射确认加载成功。

发送线程 664299 在锁 0x1f35edb0 上从 950813796154632 到 950813817276939 等待 21.122307 ms，入口采样持有者为 664298；尚无该区间匹配的释放栈。反向竞争也存在：664299 持锁 950813671464499–950813684413738，在 MediaScheduledDatagramSenderNode::progressPendingBatch 中释放，664285 在其中进入等待，历时 10.216980 ms。1 ms 采样门限仅用于诊断。临时探针在获得锁后输出长等待记录，测量会扰动临界区。

最终失败为 scheduled datagram submit exceeded its original deadline，序号 7867。提交许可耗时 1458 ns；等待 API 最长 1543820 ns；截止 11618149124 ns，观测 11619156796 ns。本包等待迟返与较早的代际锁竞争分别记录。CLI 退出 1，目标源清理退出 255，VLC 文件 0 字节。单核口径平均 CPU 173.994058%，峰值工作集 57364480 字节，droppedBuffers=0。无持续音画、漂移或重入通过结果。

```c
#define _GNU_SOURCE
#include <pthread.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <execinfo.h>
#include <stdatomic.h>
static int (*lockfn)(pthread_mutex_t*),(*unlockfn)(pthread_mutex_t*);
static __thread pthread_mutex_t *held;
static __thread long long start;
static __thread int tracing;
static long long ns(void){struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000000000LL+t.tv_nsec;}
__attribute__((constructor)) static void init(void){lockfn=dlsym(RTLD_NEXT,"pthread_mutex_lock");unlockfn=dlsym(RTLD_NEXT,"pthread_mutex_unlock");}
int pthread_mutex_lock(pthread_mutex_t *m){
 if(!lockfn)lockfn=dlsym(RTLD_NEXT,"pthread_mutex_lock");
 if(tracing || (uintptr_t)__builtin_return_address(0)!=0x916f0c)return lockfn(m);
 long long a=ns();int owner=__atomic_load_n(&m->__data.__owner,__ATOMIC_RELAXED);
 int r=lockfn(m);long long b=ns();if(!r){held=m;start=b;}
 if(b-a>1000000){tracing=1;dprintf(2,"RK751_WAIT tid=%ld owner_at_entry=%d mutex=%p a=%lld b=%lld\n",syscall(SYS_gettid),owner,(void*)m,a,b);tracing=0;}return r;
}
int pthread_mutex_unlock(pthread_mutex_t *m){
 if(!unlockfn)unlockfn=dlsym(RTLD_NEXT,"pthread_mutex_unlock");
 if(tracing || m!=held)return unlockfn(m);
 long long a=start,b=ns();held=0;int r=unlockfn(m);
 if(b-a>1000000){tracing=1;void *pc[16];int n=backtrace(pc,16);dprintf(2,"RK751_HOLD tid=%ld mutex=%p a=%lld b=%lld\n",syscall(SYS_gettid),(void*)m,a,b);backtrace_symbols_fd(pc,n,2);tracing=0;}return r;
}
```
