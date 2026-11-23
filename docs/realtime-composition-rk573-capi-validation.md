# rk573 RKMPP 四源重入 C 示例逐帧定位

按 [rk572 原规格和实际命令](realtime-composition-rk572-capi-validation.md) 运行，标识改为 rk573-capi。重新链接的 C 示例 SHA-256 与 rk572 相同。首轮四源 3831773/3831774/10484/36348 自然退出 0；示例 3831775、监控 3831777、VLC 35152。第二轮四源 3850472/3850473/25712/34380 在示例自然退出 1 后清理，目标源退出 255。VLC 经 RC quit 结束。

视频 AU 4157 编码包 222375 字节，编码提交耗时 3.374347 ms。编码器取包结束至调度缓冲创建为 57.588199 ms；这段 steady 时间可以包含按时间线等待，不能全部计作迟到。调度缓冲创建至适配取出为 0.191044 ms，适配创建耗时 0.004667 ms。适配完成至复用入口历时 52.605866 ms，进入复用至就绪仅 0.005542 ms。按 master 时间，复用就绪时已消耗该帧 100 ms 窗口的 55.201014 ms。

前一视频 AU 4156 有 295038 字节，三个前缀发布至协议提交累计 92.365354 ms，提交后至复用器恢复累计 0.251713 ms。中间的音频 AU 5967 从适配完成到进入复用等待 75.251822 ms，首批提交仅 0.487967 ms。视频 AU 4157 自身首批提交用时 30.218039 ms，复用恢复用时 0.127169 ms。尾部还需 19.032320 ms 媒体服务，仅剩 11.677109 ms。连续大帧的协议提交与共享复用器串行处理值得优先定位。尚缺前一帧三个前缀各自的完整时间区间，不能将 52.605866 ms 全部归于发送线程。

VLC 原生快照 00301 四格亮度均值 44.6/44.6/44.8/44.6，04201 与 04501 四格全黑。沿用 rk572 的离线音频命令，录制 138.20 秒，119.677029 至 138.203696 秒静音直至结束。最终 worker_errors=1、rss_bytes=63856640、cpu_machine_percent=18.750。最后音频 generation=1、sequence=5067、filtered_phase_ns=11338。本轮重入失败。

## 失败帧关联记录

```text
stage=pending_au_failure generation=1 stream=video canonical_sequence=4157 emit_master_ns=143909900861 dispatch_master_ns=144009900861 ready_master_ns=143965101875 scheduled_created_steady_ns=604237374724779 adapter_dequeued_steady_ns=604237374915823 adapted_created_steady_ns=604237374920490 write_entered_steady_ns=604237427526356 session_ready_steady_ns=604237427531898 codec_receive_begin_steady_ns=604237317133955 codec_receive_end_steady_ns=604237317136580 codec_encoder_node=2 codec_selected_token_id=4157 codec_selected_token_generation=1 codec_packet_token_id=unavailable codec_packet_token_generation=unavailable codec_token_mapping=submission_order codec_input_pts=4156 codec_timebase_num=1 codec_timebase_den=30 codec_first_accepted_send_begin_steady_ns=604237313729858 codec_first_accepted_send_end_steady_ns=604237317104205 codec_accepted_send_count=1 codec_token_output_ordinal=1 codec_packet_pts=4156 codec_packet_dts=4156 codec_packet_bytes=222375 codec_identity_incomplete=0
stage=current_au_failure generation=1 stream=video canonical_sequence=4157 emit_master_ns=143909900861 dispatch_master_ns=144009900861 published=1 completed=1 samples=1 would_block=4 incomplete=0 publish_to_protocol_commit_completed_total_ns=30218039 publish_to_protocol_commit_completed_max_ns=30218039 publish_to_protocol_commit_completed_max_prefix_offset=0 protocol_commit_completed_to_mux_resume_total_ns=127169 protocol_commit_completed_to_mux_resume_max_ns=127169 protocol_commit_completed_to_mux_resume_max_prefix_offset=0 longest_prefix_published_steady_ns=604237430238026 longest_prefix_committed_steady_ns=604237460456065
node=96 error=InvalidArgument: stage=unpublished_AU_conservative_possible_report_allowance publication=0 available_ns=143998223752 release_ns=143909903632 deadline_ns=144009900861 duration_ns=19047680 admission_path=pending_media observed_now_ns=143998150295 projected_available_ns=143998223752 remaining_ts_bytes=115432 remaining_media_datagrams=88 media_service_ns=19032320 rtcp_allowance_ns=15360
```

## 前一帧与本帧等待的重叠下界

AU 4156 的三个前缀均完成采样，incomplete=0。MediaTsPrefixCommitObservation 按 completed 的零基序号记录前缀；本次最长前缀序号为 0，首次发布时间为 604237332339081 steady ns。三个串行区间累计 92.365354 ms。FileMuxNode 在会话持有未完成输出时优先推进已有输出，ProjectMpegTsMuxSessionAdapter 在持有 AU 时拒绝写入下一 AU。前帧完成后，中间音频 AU 5967 于 604237426799219 steady ns 进入复用器，早于 AU 4157 的复用入口 604237427526356 steady ns。

AU 4157 适配完成于 604237374920490 steady ns。在此之前，前一帧从首批发布起最多占用 42.581409 ms。因此三个提交区间至少有 92.365354 − 42.581409 = 49.783945 ms 落在本帧 52.605866 ms 等待内，占至少 94.6%。这给出共享复用器持有前帧、等待协议提交和后帧排队的直接时间关联。该区间包含按速率发送应有的时间，仍需区分必要的发送间隔、发送线程迟醒和协议确认延迟。

以 50 Mbps 计算，两个视频编码包共 517413 字节，仅编码负载就需要 82.786080 ms。两帧相隔 33.333333 ms，第一帧 emit 至第二帧 deadline 共 133.333333 ms。该下界未含 TS、RTP、控制报文和其他已接纳工作，无法单独证明可调度性。仅提前从输入边取出下一帧，也不会缩短前一帧占用的发送时间。
