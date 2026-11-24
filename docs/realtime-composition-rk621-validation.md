# rk621 四源 H.264/HEVC RTP 至 H.264 720p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 重入编码实测

采用 [rk617 原规格命令](realtime-composition-rk617-validation.md)，运行号改为 rk621。目标执行 bash run.sh、bash reentry.sh，仅为 CLI 前置 LD_PRELOAD="$PWD/probe.so"。编译临时探针使用 gcc -O2 -Wall -Wextra -Werror -shared -fPIC $(pkg-config --cflags libavcodec) probe.c -ldl -lpthread -o probe.so。探针缓存成功的编码输入和输出，各最多 16384 项，进程退出时输出；保留原返回值和 errno。

首轮 runner 2951162、目标源 2951164/2951165、CLI 2951166、监控 2951168，Windows 源 36776/35392，VLC 36480。四源自然退出 0，第 301 帧四格灰度标准差 47.22/47.22/49.24/19.28，第 3901 帧全黑。重入 runner 2962828、目标源 2962829/2962830、Windows 源 29856/35344。CLI 自然退出 1，重入源清理退出 255/255/-1/-1，VLC 经 RC 42120 quit。对录制使用 rk617 的 FFmpeg silencedetect 命令，静音从 118.689229 秒持续到末尾 148.209524 秒。平均整机 CPU 18.585857%，峰值工作集 76832768 字节，workerErrors=1，末次滤后相位 13606 ns。

| 编码 PTS（1/30 秒） | 编码输出字节 | 输出关键帧标志 |
|---|---:|---:|
| 4440 | 221 | 1 |
| 4444–4448 | 每帧 43 | 0 |
| 4449 | 295038 | 0 |
| 4450 | 222375 | 0 |
| 4451 | 157434 | 0 |
| 4452 | 108909 | 0 |

整个样本仅 PTS 0 的输入具有 I 帧请求及 KEY 标志。PTS 4449–4451 的三个输入均为 pict_type=NONE、KEY=0；输出均未标为关键帧。这三帧共 674847 字节，仅视频负载按 50 Mbps 就需要 107.975520 ms 线路服务，尚未计封装、音频、RTCP 和逐包提交开销。三帧各有独立期限，不能把三帧总服务与单帧 100 ms 期限直接比较。前两帧大小还与 [rk605 的另一轮重入](realtime-composition-rk605-validation.md) 完全相同。本轮可排除额外强制关键帧请求造成这三个大包。

首错视频 AU 4452 的 codec_packet_pts=4451、codec_packet_bytes=157434，与探针逐包一致。剩余 38 个媒体报文需 8.094080 ms，窗口 8.022456 ms，纯媒体已差 71.624 µs。上一个 AU 4451 的 codec_packet_pts=4450、大小 222375 字节。后续应针对从黑场恢复时连续非关键帧的码控突发与传输余量核验方案；保留既有 GOP 和 100 ms 期限。此次带探针运行未通过重入验收。

```c
#define _GNU_SOURCE
#include <libavcodec/avcodec.h>
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <inttypes.h>
typedef struct { int64_t when,pts; int key,type,size; } Row;
static Row inputs[16384],outputs[16384];
static unsigned ni,no;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t once=PTHREAD_ONCE_INIT;
static int (*send_frame)(AVCodecContext*,const AVFrame*);
static int (*receive_packet)(AVCodecContext*,AVPacket*);
static void resolve(void){send_frame=dlsym(RTLD_NEXT,"avcodec_send_frame"); receive_packet=dlsym(RTLD_NEXT,"avcodec_receive_packet"); if(!send_frame||!receive_packet)abort();}
static int64_t now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (int64_t)t.tv_sec*1000000000+t.tv_nsec;}
int avcodec_send_frame(AVCodecContext *c,const AVFrame *f){pthread_once(&once,resolve);int r=send_frame(c,f),e=errno;if(!r&&f&&c->codec_type==AVMEDIA_TYPE_VIDEO){Row row={now(),f->pts,!!(f->flags&AV_FRAME_FLAG_KEY),f->pict_type,0};pthread_mutex_lock(&lock);inputs[ni++%16384]=row;pthread_mutex_unlock(&lock);}errno=e;return r;}
int avcodec_receive_packet(AVCodecContext *c,AVPacket *p){pthread_once(&once,resolve);int r=receive_packet(c,p),e=errno;if(!r&&p&&c->codec_type==AVMEDIA_TYPE_VIDEO){Row row={now(),p->pts,!!(p->flags&AV_PKT_FLAG_KEY),0,p->size};pthread_mutex_lock(&lock);outputs[no++%16384]=row;pthread_mutex_unlock(&lock);}errno=e;return r;}
static void dump(const char *name,Row *rows,unsigned n){for(unsigned i=n>16384?n-16384:0;i<n;i++){Row v=rows[i%16384];fprintf(stderr,"%s %u %" PRId64 " %" PRId64 " %d %d %d\n",name,i,v.when,v.pts,v.key,v.type,v.size);}}
__attribute__((destructor)) static void finish(void){dump("rk621_in",inputs,ni);dump("rk621_out",outputs,no);}
```
