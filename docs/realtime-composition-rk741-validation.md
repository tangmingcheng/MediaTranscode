# RK741 源过滤图硬件池贯通对照

在 RK739 相同运行库环境下，实机 buffer → scale_rkrga（async_depth=0）→ buffersink 提交一张 RKMPP DRM_PRIME / NV12 3840×2160 帧，从实际输出帧的 hw_frames_ctx 读回 1920×1080 池。运行命令为 d=../../out/dependency-work/ffmpeg-retry，gcc -I"$d" graph.c -L"$d/libavfilter" -L"$d/libavutil" -lavfilter -lavutil -o graph && ./graph。另两个对照用相同命令分别替换文件和程序名为 dynamic 与 late。

| 设置阶段 | 输出池 initial_pool_size | 持有两张后再申请 | 归还一张后申请 |
|---|---:|---:|---:|
| 不设置（原值 -1，PID 403748） | 0 | 0 | 0 |
| avfilter_init_str 前设 extra_hw_frames=1（PID 401853） | 2 | -12 | 0 |
| 完成初始化和连边、avfilter_graph_config 前设相同值 | 2 | -12 | 0 |

三个探针均取得输出帧。底层报告 client 12 driver is not ready 以及 legacy RGA API 提示。项目 VideoFilterGraphBuilder 已将解析连边与 avfilter_graph_config 分开，因而具备传入 planner 产品的时机。此处 2 是用于区分动态/固定行为的对照量。生产所需容量、跨代预算和物理额度背压尚未完成，不得将该值带入产品。该测试不覆盖合屏 realtime CLI。

## 临时探针

```c
#include <stdio.h>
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
 CHECK(av_hwframe_get_buffer(pool,held,0));int full=av_hwframe_get_buffer(pool,third,0);
 av_frame_unref(held);int reuse=av_hwframe_get_buffer(pool,held,0);
 printf("full=%d reuse=%d\n",full,reuse);
 r=q->initial_pool_size==2&&full==AVERROR(ENOMEM)&&reuse==0?0:-1;
 done:av_frame_free(&third);av_frame_free(&held);av_frame_free(&out);av_frame_free(&first);avfilter_graph_free(&g);av_free(par);av_buffer_unref(&input);av_buffer_unref(&dev);return r<0;
}
```

dynamic 删除设置语句，输出默认值，断言池大小与第三次申请返回值均为 0。late 将原设置语句挪到 avfilter_graph_config 紧前，其余逻辑一致。
