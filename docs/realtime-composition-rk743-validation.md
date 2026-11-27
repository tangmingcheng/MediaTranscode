# RK743 旧硬件帧池实际存活范围

实机使用 RK741 的 4K→1080p 同步过滤图及两张固定表面。两张表面具有不同的 DMA inode。销毁过滤图后，在同一进程按设备号及 inode 扫描 /proc/self/fd。保留一个完整输出 AVFrame 克隆时两张表面仍各有一个 fd，释放克隆后为 0/0，退出 0。因此即使只有一个跨代帧，旧池的全部预分配仍可能占用物理存储。

仅保留 out->buf[0] 引用的对照与最初预期不符，旧图释放后 fd 为 1/0，释放该引用仍为 1/0，探针退出失败。补充释放输入池和设备后仍为 1/0（本进程检查时刻），MPP 报 rkmpp_frames_init group deinit with 5136384 bytes not released。完整帧对照没有该诊断。没有跨进程持久泄漏证据。该对照刻意拆开描述符与帧池上下文；项目 MediaFfmpegPayloadReferences::capture 已持有 hw_frames_ctx，成员析构顺序先释放引用数组再释放上下文。RKMPP 合屏端源 tile 借用队列中的帧，RGA 作业 imendJob(...,IM_SYNC) 完成后发布独立画布，不能仅凭裸描述符对照认定该生产路径泄漏。

命令沿用 RK741 的库环境。分别对 oldpool、frame、device 执行 gcc -I"$d" NAME.c -L"$d/libavfilter" -L"$d/libavutil" -lavfilter -lavutil -o NAME 后执行 ./NAME，d=../../out/dependency-work/ffmpeg-retry。frame 把 last 改为 av_frame_clone(out)，用 av_frame_free 释放。device 在记录 c/d 之后释放 first/input/dev 并重复检查。这些是生命周期对照，未执行四源 CLI 验收。

```c
#include <stdio.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#include <stdlib.h>
#include <libavutil/hwcontext_drm.h>
static int present(struct stat id){
 DIR *d=opendir("/proc/self/fd");if(!d)return -1;int count=0;struct dirent *e;
 while((e=readdir(d))){char *end;long fd=strtol(e->d_name,&end,10);struct stat st;
 if(!*end&&!fstat((int)fd,&st)&&st.st_dev==id.st_dev&&st.st_ino==id.st_ino)++count;
 }closedir(d);return count;
}
#include <libavfilter/buffersink.h>
#include <libavfilter/buffersrc.h>
#include <libavutil/hwcontext.h>
#include <libavutil/opt.h>
int main(void){
 AVFilterGraph *g=avfilter_graph_alloc(); AVFilterContext *src=NULL,*scale=NULL,*sink=NULL;
 AVBufferRef *dev=NULL,*input=NULL; AVBufferSrcParameters *par=av_buffersrc_parameters_alloc();
 AVFrame *first=av_frame_alloc(),*out=av_frame_alloc(),*held=av_frame_alloc(),*third=av_frame_alloc();int r=-1;
 #define CHECK(expr) do{r=(expr);if(r<0){fprintf(stderr,"line=%d rc=%d\n",__LINE__,r);goto done;}}while(0)
 if(!g||!par||!first||!out||!held||!third)goto done;
 CHECK(av_hwdevice_ctx_create(&dev,AV_HWDEVICE_TYPE_RKMPP,NULL,NULL,0));
 input=av_hwframe_ctx_alloc(dev); if(!input){r=-1;goto done;}
 AVHWFramesContext *p=(void*)input->data;p->format=AV_PIX_FMT_DRM_PRIME;p->sw_format=AV_PIX_FMT_NV12;p->width=3840;p->height=2160;
 CHECK(av_hwframe_ctx_init(input));
 src=avfilter_graph_alloc_filter(g,avfilter_get_by_name("buffer"),"in");if(!src){r=-1;goto done;}
 par->format=p->format;par->width=p->width;par->height=p->height;par->time_base=(AVRational){1,30};par->hw_frames_ctx=input;
 CHECK(av_buffersrc_parameters_set(src,par));CHECK(avfilter_init_str(src,NULL));
 scale=avfilter_graph_alloc_filter(g,avfilter_get_by_name("scale_rkrga"),"scale");if(!scale){r=-1;goto done;}
 scale->extra_hw_frames=1;
 CHECK(avfilter_init_str(scale,"w=1920:h=1080:async_depth=0"));
 CHECK(avfilter_graph_create_filter(&sink,avfilter_get_by_name("buffersink"),"out",NULL,NULL,g));
 CHECK(avfilter_link(src,0,scale,0)); CHECK(avfilter_link(scale,0,sink,0));CHECK(avfilter_graph_config(g,NULL));
 CHECK(av_hwframe_get_buffer(input,first,0));first->pts=0;
 CHECK(av_buffersrc_add_frame(src,first));CHECK(av_buffersink_get_frame(sink,out));
 AVBufferRef *pool=out->hw_frames_ctx;if(!pool){r=-1;goto done;}AVHWFramesContext *q=(void*)pool->data;
 printf("output=%dx%d initial_pool_size=%d\n",q->width,q->height,q->initial_pool_size);
 CHECK(av_hwframe_get_buffer(pool,held,0));struct stat ids[2];AVDRMFrameDescriptor *d0=(void*)out->data[0],*d1=(void*)held->data[0];
 if(fstat(d0->objects[0].fd,&ids[0])||fstat(d1->objects[0].fd,&ids[1])){r=-1;goto done;}
 AVBufferRef *last=av_buffer_ref(out->buf[0]);if(!last){r=-1;goto done;}
 av_frame_unref(held);av_frame_unref(out);avfilter_graph_free(&g);
 int a=present(ids[0]),b=present(ids[1]);av_buffer_unref(&last);
 int c=present(ids[0]),d=present(ids[1]);
 printf("distinct=%d held_fds=%d,%d after_unref=%d,%d\\n",ids[0].st_ino!=ids[1].st_ino,a,b,c,d);
 r=(ids[0].st_ino!=ids[1].st_ino&&a>0&&b>0&&c==0&&d==0)?0:-1;
 done:av_frame_free(&third);av_frame_free(&held);av_frame_free(&out);av_frame_free(&first);avfilter_graph_free(&g);av_free(par);av_buffer_unref(&input);av_buffer_unref(&dev);return r<0;
}
```
