# RK748 RKMPP 帧池归还与分配解耦

针对 RK739 的实机锁持有者证据，仓库保存目标 FFmpeg 补丁 ffmpeg-buffer-pool-get-lock.patch，基于目标 checkout 92aec19。新锁串行化同一池的 get 与注销；旧锁只在访问空闲链表时由 get 持有，调用 alloc/alloc2 前释放。分配回调继续串行，分配失败仍返回 NULL。两个独立审查者均通过源码复审。分配期间归还一块缓冲可能增加池高水位，旧池最终析构仍可能耗时。上游参考 [AVBufferPool](https://ffmpeg.org/doxygen/trunk/buffer_8c_source.html)。本补丁是项目维护的目标机改动。

隔离版仅重新编译 buffer.o，用目标机原 libavutil 链接命令和其余原对象链接到项目 out/dependency-work/rk748-pool/libavutil.so.60；原始库未覆盖。四源命令沿用 RK747，标识 rk748；在该次进程 LD_LIBRARY_PATH 首位加入隔离目录，回退时省略该项。CLI 572053，源 572051/572052、36476/6532，监控 572055/572056，VLC 34120。122 次候选归还最长 35292 ns，游标 6 的四次合计 74670 ns。短实测不能证明长期延迟和内存高水位。首错为 scheduled datagram submit exceeded its original deadline，序号 253，deadline_ns=5003900674 observed_at_ns=5006255173，超期 2.354499 ms。等待 API 墙钟 2.704375 ms。CPU 单核口径平均 149.68%，峰值工作集 61992960 B，droppedBuffers=0。CLI 退出 1，目标机源清理退出 255，VLC 录制 0 B；无重入和漂移验收结果。

附加实机双线程对照：第二次分配回调等待首块归还通知，最长一秒。同一程序分别使用原库和隔离库，均成功分配两次；原库 return_during_alloc=0（PID 577431），隔离版为 1（PID 577542）。此结果验证了锁行为的变化，无需从两次媒体运行耗时差推定因果。

```c
#include <libavutil/buffer.h>
#include <pthread.h>
#include <stdio.h>
#include <time.h>
static pthread_mutex_t m=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv=PTHREAD_COND_INITIALIZER;
static int calls,entered,returned,during;
static AVBufferPool *pool;
static AVBufferRef *second;
static AVBufferRef *allocate(size_t n){
 pthread_mutex_lock(&m);
 if(++calls==2){
  struct timespec until;clock_gettime(CLOCK_REALTIME,&until);until.tv_sec++;
  entered=1;pthread_cond_broadcast(&cv);
  while(!returned && !pthread_cond_timedwait(&cv,&m,&until)){}
  during=returned;
 }
 pthread_mutex_unlock(&m);return av_buffer_alloc(n);
}
static void *get(void *opaque){second=av_buffer_pool_get(pool);return NULL;}
int main(void){
 pool=av_buffer_pool_init(64,allocate);
 AVBufferRef *first=av_buffer_pool_get(pool);pthread_t t;if(!first||pthread_create(&t,NULL,get,NULL))return 2;
 pthread_mutex_lock(&m);while(!entered)pthread_cond_wait(&cv,&m);pthread_mutex_unlock(&m);
 av_buffer_unref(&first);
 pthread_mutex_lock(&m);returned=1;pthread_cond_signal(&cv);pthread_mutex_unlock(&m);
 pthread_join(t,NULL);int ok=second!=NULL;av_buffer_unref(&second);av_buffer_pool_uninit(&pool);
 printf("return_during_alloc=%d allocations=%d\n",during,calls);return !ok;
}
```
