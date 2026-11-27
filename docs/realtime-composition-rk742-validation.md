# RK742 同一硬件表面的别名与归还时刻

复用 RK741 的同步 3840×2160 NV12 → 1920×1080 RKMPP 滤镜及两张表面，仅替换图输出的引用寿命测试。gcc -I"$d" alias.c -L"$d/libavfilter" -L"$d/libavutil" -lavfilter -lavutil -o alias && ./alias，d 和运行库选择同 RK741。输出 initial_pool_size=2、with_alias=-12、with_descriptor=-12、after_descriptor=0。保留另一张独立表面占用第二个槽；释放原输出 AVFrame 后克隆帧仍占用第一个槽。继续释放克隆帧，仅持有 av_buffer_ref(out->buf[0]) 仍无法取得第三张，释放该 AVBufferRef 后可以再次取得。设备实测只覆盖引用寿命，不是四源验收。

VideoFilterNode::emitFrame 在发布前将逻辑 reservation 附到 MediaBuffer；MediaBuffer::attachPayloadCredit 保存 shared_ptr。项目另外已有 retainMediaFfmpegPayload(AVFrame&) 将所有平面的引用事务式绑定到共享 lease，PayloadOwner 的 allocation 在 credit 之前析构，保证先归还原引用再释放额度。现有过滤/编码输入路径已使用该组件；继续实现时应复用其别名寿命机制，并分别核对过滤输出的物理池身份、预发布内部持有量及世代重叠。仅统计 wrapper 销毁次数不足以向物理池返还额度。

```c
#include <stdio.h>
#include <libavfilter/buffersink.h>
#include <libavfilter/buffersrc.h>
#include <libavutil/hwcontext.h>
#include <libavutil/opt.h>
int main(void){
 AVFilterGraph *g=avfilter_graph_alloc(); AVFilterContext *src=NULL,*scale=NULL,*sink=NULL;
 AVBufferRef *dev=NULL,*input=NULL,*descriptor=NULL,*pool_owner=NULL; AVFrame *alias=NULL; AVBufferSrcParameters *par=av_buffersrc_parameters_alloc();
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
 pool_owner=av_buffer_ref(pool);alias=av_frame_clone(out);descriptor=av_buffer_ref(out->buf[0]);if(!pool_owner||!alias||!descriptor){r=-1;goto done;}
 CHECK(av_hwframe_get_buffer(pool_owner,held,0));av_frame_unref(out);
 int with_alias=av_hwframe_get_buffer(pool_owner,third,0);av_frame_unref(third);av_frame_free(&alias);
 int with_descriptor=av_hwframe_get_buffer(pool_owner,third,0);av_frame_unref(third);av_buffer_unref(&descriptor);
 int after_descriptor=av_hwframe_get_buffer(pool_owner,third,0);
 printf("with_alias=%d with_descriptor=%d after_descriptor=%d\n",with_alias,with_descriptor,after_descriptor);
 r=with_alias==AVERROR(ENOMEM)&&with_descriptor==AVERROR(ENOMEM)&&after_descriptor==0?0:-1;
 goto done;
 done:av_frame_free(&alias);av_buffer_unref(&descriptor);av_buffer_unref(&pool_owner);av_frame_free(&third);av_frame_free(&held);av_frame_free(&out);av_frame_free(&first);avfilter_graph_free(&g);av_free(par);av_buffer_unref(&input);av_buffer_unref(&dev);return r<0;
}
```
