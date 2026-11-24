# rk623 四源 H.264/HEVC RTP 至 H.264 720p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 的 P 帧 QP 下限对照

采用 [rk622 的 FFmpeg、独立 CLI、VLC 与监控命令](realtime-composition-rk622-validation.md)，运行号改为 rk623。目标机执行 bash run.sh，CLI 前置 LD_PRELOAD="$PWD/probe.so"。在 rk622 观测器末尾增加下列打开编码器探针，编译命令增加 $(pkg-config --libs libavutil)。只在编码器私有 qp_min 未指定时设为目标 MPP H.264 模块的初始值 8。两次打开编码器均打印 before=-1 after=8 result=0。I 帧配置、帧率、码率、出口容量及期限保持原规格。

目标 runner 3011946、源 3011948/3011949、CLI 3011950、监控 3011952，Windows 源 33424/17572、VLC 35676。VLC 第 301 帧四象限亮度标准差 16.27/16.27/21.56/19.26。首轮仍有四源在发送时 CLI 自然退出 1；四源随后均自然退出 0。VLC 经 RC 42120 quit。按 rk622 同一 FFmpeg silencedetect 命令分析 107.74 秒录制，未报告持续一秒以上的静音。未执行重入、未取得恢复画质对照。平均整机 CPU 22.830065%，峰值工作集 67055616 字节，workerErrors=1，末次滤后相位 13606 ns。

首错为复用节点 96 的 pending_media。输入 PTS 3240 没有强制关键帧请求，输出为 GOP 60 的关键帧，290620 字节，平均 QP 13；此前 PTS 3060、3120、3180 的关键帧大小分别为 235392、213045、232260 字节。失败 AU 3241 在进入复用前，适配完成至复用写入仅 0.227796 ms。该 AU 自身已有两个前缀发布并完成协议提交，发布至协议提交合计 58.002847 ms，提交后至复用恢复合计 0.250838 ms。剩余 56 个媒体报文至少需 12.119680 ms，预计窗口 7.922141 ms；不含 RTCP 已差 4.197539 ms。此例证明单改 P 帧下限仍不能满足整条链路。因首轮提前终止，无法判断其对黑场重入的影响。

```c
#include <libavutil/opt.h>
#include <string.h>
static int (*real_open)(AVCodecContext*,const AVCodec*,AVDictionary**);
static pthread_once_t open_once=PTHREAD_ONCE_INIT;
static void resolve_open(void){real_open=dlsym(RTLD_NEXT,"avcodec_open2");if(!real_open)abort();}
int avcodec_open2(AVCodecContext *c,const AVCodec *codec,AVDictionary **opts){
 pthread_once(&open_once,resolve_open);
 if(codec && !strcmp(codec->name,"h264_rkmpp") && av_codec_is_encoder(codec)){
 int64_t before=-99;
 if(!c->priv_data || av_opt_get_int(c->priv_data,"qp_min",0,&before)<0 || before!=-1 ||
 (opts && av_dict_get(*opts,"qp_min",NULL,0)) || av_opt_set_int(c->priv_data,"qp_min",8,0)<0) return AVERROR(EINVAL);
 int r=real_open(c,codec,opts);int64_t after=-99;
 if(r>=0 && (av_opt_get_int(c->priv_data,"qp_min",0,&after)<0 || after!=8))return AVERROR(EINVAL);
 fprintf(stderr,"rk623_open before=%lld after=%lld result=%d\n",(long long)before,(long long)after,r);return r;
 }
 return real_open(c,codec,opts);
}
```
