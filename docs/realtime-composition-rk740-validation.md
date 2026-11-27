# RK740 实机固定硬件表面池能力

目标机原有 rkrga_common.c 相对依赖 checkout 已有本地修改，同步 scale_rkrga（async_depth==0）在 extra_hw_frames 非负时，于 av_hwframe_ctx_init 前设置 initial_pool_size=1+extra_hw_frames。hwcontext_rkmpp.c 的分配回调达到正数 initial_pool_size 后返回 NULL。应用的 filterReferences 来源于最终图的引用持有量，MediaSourceFrameOwnershipStoragePlanner 对 wrapper 附属数据计费。不能将 9810 个引用等价成独立 DMA 表面并全部预热。

为核验当前动态库，使用与 RK739 相同环境，编译并在目标机运行下列独立能力探针。命令 d=../../out/dependency-work/ffmpeg-retry，然后 gcc -I"$d" pool.c -L"$d/libavutil" -lavutil -o pool && ./pool。PID 392341；MPP 打印 client 12 driver is not ready，随后 full=-12 reuse=0 same_fd=1，退出 0。持有两个表面时申请第三个返回 ENOMEM，归还一个后可以再次取得相同 DMA fd。数量 2 和 NV12 1920×1080 仅用于验证边界；不能作为生产池容量。只验证设备帧池，未验证过滤图参数传播或真实链路。生产采用固定预分配前必须在滤镜申请前以唯一物理表面的额度背压，同时覆盖代际重入时的物理存储重叠，否则池耗尽会直接变成分配失败。

```c
#include <stdio.h>
#include <libavutil/hwcontext.h>
#include <libavutil/frame.h>
#include <libavutil/hwcontext_drm.h>
int main(void) {
 AVBufferRef *dev=NULL,*pool=NULL; AVFrame *a=av_frame_alloc(),*b=av_frame_alloc(),*c=av_frame_alloc();int ok=0;
 if (!a||!b||!c||av_hwdevice_ctx_create(&dev,AV_HWDEVICE_TYPE_RKMPP,NULL,NULL,0)<0||!(pool=av_hwframe_ctx_alloc(dev))) goto done;
 AVHWFramesContext *p=(void*)pool->data;p->format=AV_PIX_FMT_DRM_PRIME;p->sw_format=AV_PIX_FMT_NV12;p->width=1920;p->height=1080;p->initial_pool_size=2;
 if(av_hwframe_ctx_init(pool)<0||av_hwframe_get_buffer(pool,a,0)<0||av_hwframe_get_buffer(pool,b,0)<0) goto done;
 int fd=((AVDRMFrameDescriptor*)a->data[0])->objects[0].fd;
 int full=av_hwframe_get_buffer(pool,c,0);av_frame_unref(a);av_frame_unref(c);int reuse=av_hwframe_get_buffer(pool,c,0);
 printf("full=%d reuse=%d same_fd=%d\n",full,reuse,reuse==0&&((AVDRMFrameDescriptor*)c->data[0])->objects[0].fd==fd);
 ok=full<0&&reuse==0&&((AVDRMFrameDescriptor*)c->data[0])->objects[0].fd==fd;
 done: av_frame_free(&c);av_frame_free(&b);av_frame_free(&a);av_buffer_unref(&pool);av_buffer_unref(&dev);return !ok;
}
```
