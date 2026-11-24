# RK642–643 四源 4K30 H.264 VBR 首帧自适应 QP 对照

按 [RK641](realtime-composition-rk641-validation.md) 同一四路 FFmpeg、4K realtime CLI、VLC 和监控命令，替换轮次号，CLI 命令前加 LD_PRELOAD="$PWD/probe.so"。出口 50 Mbps、上限 100 ms、H.264 VBR 8–12 Mbps 及 AAC 192 kbps 不变。目标 FFmpeg rkmppenc.c 在未设初始 QP 时采用 26；MPP mpp_enc_impl.c 将 rc:qp_init 传给 init_quality，rc_model_v2.c 对非正初始值在首个帧内帧有位目标时调用 cal_first_i_start_qp，使用实际目标与宏块数。此处只在进程内设置私有选项，不改依赖。

RK642 runner 3638531、FFmpeg 3638533/3638534/35084/15736、CLI 3638535、监控 3638537、VLC 24664。首次探针仅匹配名字 h264_rkmpp，错误地匹配同名解码器，CLI 在视频解码器打开时报 EINVAL，退出 1。该轮不能判断编码效果。

RK643 增加 av_codec_is_encoder 后重新执行 bash run.sh。源 3641651/3641652/40424/26280、CLI 3641653、监控 3641655、VLC 19100。两次编码器打开均回读 qp_before=-1 qp_after=0 mode=0 open=0；未直接观测最终帧 QP。首 AU 287908 字节，上轮为 349200 字节；不同实流的画面和调度不完全相同。首帧两个前缀已提交，累计发布至提交 52.612306 ms，提交至恢复 0.093043 ms。节点 96 pending_media 拒绝剩余 70688 TS 字节、54 报。起点 23922777839 ns、协议截止 23932693821 ns，剩余 9.915982 ms，媒体与保守 RTCP 分别需 11.655680 和 0.015360 ms，缺口 1.755058 ms。CLI 自然退出 1，workerErrors=1、峰值工作集 113242112 字节、短程整机口径 CPU 48.351648%、filtered_phase_ns=11337。

两轮均在失败后清理四源，目标源分别退出 255；VLC 经 RC quit，各自录制为 0 字节。没有音画或重入验收结果。仅调整首帧 QP 不足以解决此配置，未纳入生产。

临时探针内容如下，在 rk643 目录执行 gcc -shared -fPIC -O2 -I../../out/dependency-work/prefix-ffmpeg-cancel-20261118/include probe.c -L../../out/dependency-work/prefix-ffmpeg-cancel-20261118/lib -lavcodec -lavutil -ldl -lpthread -o probe.so，随后执行 bash run.sh。RK642 使用相同源码去掉编码器身份判断，打印轮号相应替换。

```c
#define _GNU_SOURCE
#include <dlfcn.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <libavcodec/avcodec.h>
#include <libavutil/opt.h>
static int (*open_codec)(AVCodecContext*,const AVCodec*,AVDictionary**);
static pthread_once_t once=PTHREAD_ONCE_INIT;
static void resolve(void){open_codec=dlsym(RTLD_NEXT,"avcodec_open2");if(!open_codec)abort();}
int avcodec_open2(AVCodecContext*c,const AVCodec*k,AVDictionary**o){
 pthread_once(&once,resolve);
 if(k && av_codec_is_encoder(k) && !strcmp(k->name,"h264_rkmpp")){
 int64_t q=-99; if(av_opt_get_int(c->priv_data,"qp_init",0,&q)<0 || q!=-1)return AVERROR(EINVAL);
 if(av_opt_set_int(c->priv_data,"qp_init",0,0)<0)return AVERROR(EINVAL);
 int r=open_codec(c,k,o);int64_t after=-99,mode=-99;
 av_opt_get_int(c->priv_data,"qp_init",0,&after);av_opt_get_int(c->priv_data,"rc_mode",0,&mode);
 fprintf(stderr,"rk643 qp_before=%lld qp_after=%lld mode=%lld open=%d\n",(long long)q,(long long)after,(long long)mode,r);
 return r;}return open_codec(c,k,o);}
```
