# RKMPP 四源发送线程调度权重对照

本轮真实 CLI、FFmpeg、VLC、监控与离线音频命令和目标机脚本均沿用 [rk531](realtime-composition-rk531-validation.md)，将 rk531 替换为 rk537。唯一调度干预为首轮启动后执行 renice -n -10 -p 2184689。ps -T -p 2183369 -o spid,ni,cls,comm 确认 mt-n102 为 -10、普通调度，主线程仍为 0。本数值仅为本次可逆对照。

首轮 runner 2183365、目标源 2183367/2183368、CLI 2183369、监控 2183371、Windows 源 38064/35480、VLC 26528。四源首轮均退出 0。VLC 原生第 1201 帧显示四格，左下 frame=1203、PTS=40.100000；第 3901 帧全黑。同一 CLI 重入 runner 2199279，目标源 2199280/2199281，Windows 源 38592/28208。CLI 自行退出 1。目标源清理退出 255，Windows 两源按 PID 清理，VLC 通过 RC quit 关闭。CLI 平均整机口径进程 CPU 18.046840%，132 秒 RSS 67560 KiB。接收录制 140.43 秒，119.594739 至 140.430454 秒低于 -60 dB，重入音频恢复与持续 A/V 漂移未通过。

本轮失败发生在视频 AU 4222，编码包 222375 字节，emit→dispatch 确为 100 ms。适配完成到进入 mux 用时 61.444759 ms；mux session ready 已晚于 emit 56.599560 ms。首个前缀发布至协议提交完成 30.834236 ms，提交完成至 mux 恢复 0.071751 ms。剩余 AU 的准入错误为 stage=unpublished_AU_conservative_possible_report_allowance publication=0 available_ns=147039745835 release_ns=146983576487 deadline_ns=147050240339 duration_ns=19047680，可用 10.494504 ms，需求 19.047680 ms，短缺 8.553176 ms。上述稳态与主时钟区间有重叠，不能相加。提高发送线程普通调度权重未使此次重入通过。下一步应核查同一 mux 接受该帧之前占用的协议工作与共享出口需求。

下列为 CLI 原始关联行。

```text
[2026-11-20 12:59:25.356] [info] [graph][runtime.node] au_processing_trace stage=pending_au_failure generation=1 stream=video canonical_sequence=4222 emit_master_ns=146950240339 dispatch_master_ns=147050240339 ready_master_ns=147006839899 scheduled_created_steady_ns=351313948990797 adapter_dequeued_steady_ns=351313949218884 adapted_created_steady_ns=351313949223259 write_entered_steady_ns=351314010668018 session_ready_steady_ns=351314010672685 codec_receive_begin_steady_ns=351313895005666 codec_receive_end_steady_ns=351313895007999 codec_encoder_node=2 codec_selected_token_id=4222 codec_selected_token_generation=1 codec_packet_token_id=unavailable codec_packet_token_generation=unavailable codec_token_mapping=submission_order codec_input_pts=4221 codec_timebase_num=1 codec_timebase_den=30 codec_accepted_send_count=1 codec_token_output_ordinal=1 codec_packet_pts=4221 codec_packet_dts=4221 codec_packet_bytes=222375 codec_identity_incomplete=0
[2026-11-20 12:59:25.357] [info] [graph][runtime.node] ts_prefix_commit_summary stage=current_au_failure generation=1 stream=video canonical_sequence=4222 emit_master_ns=146950240339 dispatch_master_ns=147050240339 published=1 completed=1 samples=1 would_block=5 incomplete=0 publish_to_protocol_commit_completed_total_ns=30834236 publish_to_protocol_commit_completed_max_ns=30834236 publish_to_protocol_commit_completed_max_prefix_offset=0 protocol_commit_completed_to_mux_resume_total_ns=71751 protocol_commit_completed_to_mux_resume_max_ns=71751 protocol_commit_completed_to_mux_resume_max_prefix_offset=0
[2026-11-20 12:59:25.357] [info] [graph][runtime.node] au_processing_trace stage=previous_completed_au_trace generation=1 stream=audio canonical_sequence=6060 emit_master_ns=146939945554 dispatch_master_ns=147039945554 ready_master_ns=147006156513 scheduled_created_steady_ns=351313926073280 adapter_dequeued_steady_ns=351313926454495 adapted_created_steady_ns=351313926456828 write_entered_steady_ns=351314009982881 session_ready_steady_ns=351314009989590 codec_identity=unavailable
[2026-11-20 12:59:25.357] [info] [graph][runtime.node] ts_prefix_commit_summary stage=previous_completed_au generation=1 stream=audio canonical_sequence=6060 emit_master_ns=146939945554 dispatch_master_ns=147039945554 published=1 completed=1 samples=1 would_block=1 incomplete=0 publish_to_protocol_commit_completed_total_ns=420591 publish_to_protocol_commit_completed_max_ns=420591 publish_to_protocol_commit_completed_max_prefix_offset=0 protocol_commit_completed_to_mux_resume_total_ns=44042 protocol_commit_completed_to_mux_resume_max_ns=44042 protocol_commit_completed_to_mux_resume_max_prefix_offset=0
```

## 编码包大小与发送需求核验

目标机用本轮同一 FFmpeg 候选目录执行 ffmpeg -hide_banner -h encoder=h264_rkmpp，并核对对应 libavcodec/rkmppenc.c 第 581–601 行。VBR 设置 rc:bps_target/min/max；对于正 rc_buffer_size，封装层按 rc_buffer_size/max_bps 整除，仅在结果大于零时设置以秒计的 rc:stats_time。MPP 源码虽然有 rc:super_i_thd，当前 FFmpeg 编码器帮助未提供对应逐帧大小限制。项目的 MediaEncoderPacketCapacityPreflight 还使用表面对齐后的缓冲容量来规划存储。不能据这些字段认定 12 Mbps、30 fps 就要求每帧不超过 50000 字节。

本轮视频 AU 4222 为 222375 字节。在 50 Mbps 出口，仅视频净荷的理想串行时间为 35.580 ms，未计 TS/RTP 封装、音频、维护报文和用户态发送开销。编码器已返回该包至 scheduler 创建记录相差 53.982798 ms。前一音频 AU 6060 在适配完成至进入 mux 间也等待了 83.526053 ms。两个 AU 的等待有重叠，提示应从共享 mux 排队和物理出口的连续服务量调查；目前没有证据把全部延迟归于编码器，或通过收紧 QP、缩小 GOP 等改变验收规格。

## 发送规划输入的可证伪偏差

合屏入口 MediaRealtimeCompositionPreparer 调用 planOpenContract 时启用 lowLatency。按本轮 12000 kbps 上限、30 fps，MediaEncoderRateControlPlanner 生成 400 kbit 缓冲。MediaEncoderEmissionPreflightAdapter 校验打开后的 rc_buffer_size 与请求相同，再用 50000 字节缓冲加 50000 字节单帧峰值折算量，得到视频 maximumBurstPayloadBytes=100000。这是从本轮配置和成功预检路径重算的值。目标 FFmpeg 向 MPP 传递的 stats_time 是整秒，400000/12000000 整除为零，因此这段代码没有设置对应统计时长。真实单帧 222375 字节已经超过上述估计 122375 字节。

MediaRealtimeDeploymentPlanner 使用该 burst 产品计算线速突发和目标驻留时间，另用 maximumAccessUnitPayloadBytes 计算原子包容量。对 RKMPP，打开 AVCodecContext 后读回请求值不足以证明硬件执行了该突发上限。MPP 的 [RC 实现](https://github.com/rockchip-linux/mpp/blob/develop/mpp/codec/rc/rc_model_v2.c) 有独立的 super_mode、I/P 帧阈值与大小优先策略。该偏差表明发送规划的输入依据需要修正；单帧超出估计并未量化同一窗口的累计负载，也不能证明修正估计即可消除发送超期。后续需按真实后端能力区分可执行的码控约束、内存容量和已观测的编码输出，保留实际物理截止时间。

## rk538 目标 MPP 的重编码上限复核

对 560734e83e7d3d8a0a2a337d07108f04f4030caa 对应候选库运行独立 C 调用，直接调用 H.264 普通 RC 回调 rc_model_v2_check_reenc。设 RC_VBR、超帧重编码、I/P 阈值 800000 bit、实际 1779000 bit、允许和已用重编码次数均为 1。PID 2242954 输出 mode=0 exceeded=-1 result=0 reencode=0 drop=0，退出 0；之前使用默认零初始化 mode 的 PID 2241597 得到相同结果。两次加载均出现 client 12 driver is not ready。该调用验证的是码控回调的终止分支，不涉及实际硬件发帧；1779000 bit 对应 rk537 的编码包长度，此处帧类型为人为设置的 I 帧。该模式允许超限后结束重编码，planner 不能把 super_i_thd/super_p_thd 当作严格的逐帧保证。

目标机使用 mpp_rc 的 flags.make 中 C_INCLUDES；d 指向 out/dependency-work/mpp-lineage，m 指向候选 MPP 安装前缀。命令为 gcc $flags -I"$d/mpp/codec/rc" acceptance/rk538/rc.c -L"$m/lib" -Wl,-rpath,"$m/lib" -lrockchip_mpp -o acceptance/rk538/rc，随后执行 LD_LIBRARY_PATH="$m/lib" acceptance/rk538/rc。复核源码如下。

```c
#include <stdio.h>
#include "rc_ctx.h"
#include "rc_model_v2.h"
extern MPP_RET check_super_frame(RcModelV2Ctx *, EncRcTaskInfo *);
int main(void) {
 RcModelV2Ctx ctx = {0};
 EncRcTask task = {0};
 ctx.usr_cfg.mode=RC_VBR; ctx.usr_cfg.stats_time=1;
 ctx.usr_cfg.super_cfg.super_mode=MPP_ENC_RC_SUPER_FRM_REENC;
 ctx.usr_cfg.super_cfg.super_i_thd=800000;
 ctx.usr_cfg.super_cfg.super_p_thd=800000;
 ctx.usr_cfg.max_reencode_times=1;
 ctx.reenc_cnt=1;
 task.info.frame_type=INTRA_FRAME;
 task.info.bit_real=1779000;
 if(mpp_data_init_v2(&ctx.stat_bits,2,0)!=MPP_OK) return 3;
 int exceeded=check_super_frame(&ctx,&task.info);
 int result=rc_model_v2_check_reenc(&ctx,&task);
 printf("mode=%d exceeded=%d result=%d reencode=%u drop=%u\n",ctx.usr_cfg.mode,exceeded,result,task.frm.reencode,task.frm.drop);
 mpp_data_deinit_v2(ctx.stat_bits);
 return !(exceeded!=MPP_OK && result==MPP_OK && !task.frm.reencode && !task.frm.drop);
}
```

## 前缀等待和共享出口下界

已沿实际提交链核对，sender 在 transport 返回提交成功后进入 recordSubmittedPrefix；MediaTsProtocolCommitReservation 只有在前缀所有条目均已提交时才提交 cursor token。MediaMpegTsProtocolDatagramBatchBuffer 然后唤醒 mux。失败视频 4222 的游标提交完成至 mux 恢复仅 0.071751 ms。即使这一段为零，也补不上已测得的 8.553176 ms 缺口；发布至提交完成的 30.834236 ms 包含发送服务，不能全部计为线程空等。

按本规格的最有利装包条件，222375 字节至少需要 ceil(222375/184)=1209 个 188 字节 TS 包，7 个 TS 包组成一个 RTP 报文时至少需要 173 报。每报按当前出口模型计 40 字节 RTP/UDP/IPv4 开销，至少 234212 字节，在 50 Mbps 下需 37.473920 ms。该下界忽略 PES、适配字段、维护报文、音频与其他竞争。mux 准备就绪到原始截止时间实际仅剩 43.400440 ms，留给上述额外工作及所有调度和提交成本的时间至多 5.926520 ms。这一结果支持优先定位 mux 接手之前的排队积压；提前确认尚未物理提交的协议事务会破坏现行错误传播与连续性保障。
