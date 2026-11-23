# rk603 四源 H.264/HEVC RTP 转 720p30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP 单格池归因

沿用 [rk593](realtime-composition-rk593-validation.md) 四源 FFmpeg、CLI、VLC、监控命令，将标识替换为 rk603。执行 bash run.sh，单独给 CLI 命令增加 LD_PRELOAD="$PWD/probe.so"。失源后使用同一 CLI 执行 bash reentry.sh，并重新启动两路 Windows FFmpeg。FD 软上限沿用 1024。探针会增加取帧开销，本轮用于诊断。

目标 runner 393121、源 393124/393125、CLI 393126、监控 393128；Windows 源 37536/8984、VLC 34492。VLC 原生第 601 帧四格灰度标准差 20.1、20.1、21.0、25.4。四个首轮源均自然退出 0。第 3601 帧为全黑。重入 runner 405707、目标源 405708/405709、Windows 源 13504/11384。

| CLI 存活时间 | 打开的不同 DMA-BUF inode 数 | 首轮四个运行池仍打开的不同单格 inode 数（按池固定排序） |
|---|---:|---|
| 108 秒 | 767 | 110、123、170、170 |
| 122 秒 | 684 | 0、150、170、170 |
| 131 秒 | 194 | 0、0、0、0 |

四池各累计出现 135、150、170、170 个不同 inode。四个初始化池各出现一个单格 inode，三个时点均未保持打开。调用方返回地址均在实际加载的 libavfilter 内，偏移 0x147a1c；反汇编前一条指令为 bl av_hwframe_get_buffer@plt。重入时两个新池在 CLI 退出前各观察到 17、16 个 inode。样本证明首轮有数百个单格对象归属于四个运行池，源停止后首轮这些 inode 全部从 CLI 描述符表消失。每个对象仍被下游帧引用还是在池内空闲，单看 FD 无法区分。后续应关联首次分配时刻、下游帧交还时刻和 DAG 边队列深度。

CLI 重入自然退出 1，首错 TS accepted-work admission check exceeds original deadline，pending_media、publication=0。相邻视频编码包为 295038、222375 字节。后包时刻 145039432362 ns，期限 145069275781 ns，剩余 29.843419 ms；需求 37.489280 ms，差 7.645861 ms。四个旧池的 inode 在重入前已全部消失，重入仍能触发相邻大帧准入失败。本轮平均整机口径 CPU 19.248569%，峰值工作集 70664192 字节，encodedPacketsPushed=46882，末次 filtered_phase_ns=9071。使用 rk602 相同 silencedetect 命令读取 rk603 录制，115.585782–139.417846 秒静音至尾，重入音画未通过。按 PID 清理重入源，目标两源退出 255，VLC 经 RC 42120 quit。

临时探针通过 gcc -shared -fPIC -O2 -I../../out/dependency-work/prefix-ffmpeg-cancel-20261118/include probe.c -ldl -lpthread -o probe.so 编译。各时点执行 python3 sample.py，将进程当前持有的 inode 与已记录的取帧结果相交。

```c
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_drm.h>

static pthread_once_t once = PTHREAD_ONCE_INIT;
static int (*real_get)(AVBufferRef *, AVFrame *, int);
static void resolve(void) {
    real_get = dlsym(RTLD_NEXT, "av_hwframe_get_buffer");
    if (!real_get) abort();
}
int av_hwframe_get_buffer(AVBufferRef *pool, AVFrame *frame, int flags) {
    pthread_once(&once, resolve);
    int result = real_get(pool, frame, flags);
    if (!result && frame->format == AV_PIX_FMT_DRM_PRIME && frame->width == 640 && frame->height == 360) {
        AVDRMFrameDescriptor *drm = (void *)frame->data[0];
        struct stat st;
        if (drm->nb_objects && fstat(drm->objects[0].fd, &st) == 0)
            fprintf(stderr, "rk603_pool %p %lu %p\n", (void *)pool->data, (unsigned long)st.st_ino, __builtin_return_address(0));
    }
    return result;
}
```

```python
import os,collections
p=393126
live=set()
for f in os.listdir('/proc/%d/fd'%p):
    name='/proc/%d/fd/%s'%(p,f)
    try:
        if os.readlink(name).startswith('/dmabuf'): live.add(os.stat(name).st_ino)
    except FileNotFoundError: pass
pools=collections.defaultdict(set)
for line in open('cli-error.log', errors='replace'):
    if line.startswith('rk603_pool '):
        _,pool,ino,pc=line.split()
        pools[pool].add(int(ino))
print('live',len(live),'per_pool', sorted((len(v&live),len(v),k) for k,v in pools.items()))
```
