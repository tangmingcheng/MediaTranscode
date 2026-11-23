# rk549 重编码执行路径核验

rk547/rk548 的 MPP 配置读回显示允许重编码一次。为核实这项配置在现有非阻塞路径上是否执行，在目标板对实际加载的 librockchip_mpp.so 设置三个临时函数入口 uprobe。锁定库中的符号与偏移分别为 mpp_enc_async_thread 0xc9a80、mpp_enc_thread 0xc6cd0、rc_check_reenc 0xdc670。独立 tracefs 实例 mt_rk549 随每轮结束释放，移除本轮探针。第一次使用追加模式打开 tracefs 失败（EINVAL），改用 os.open / os.write 后完成采集。

命令为 `ffmpeg -hide_banner -nostdin -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -vf format=nv12 -c:v h264_rkmpp -rc_mode VBR -b:v 8M -maxrate 12M -bufsize 400k -super_frame_retry_bits 800000 -frames:v 60 -f null -`。使用 rk547 相同 MPP、FFmpeg 可执行程序和依赖路径。此项只检查硬件编码线程和调用次数，不计作合屏验收。

* 使用 ffmpeg-retry/libavcodec 时，PID 2806782 完成 60 帧，返回 0。两次配置读回均为 800000 bit、一次重试、关闭拆包及丢帧。三个入口命中次数依次为 1、0、0。目标 FFmpeg 在 mpp_init 前设置 MPP_TIMEOUT_NON_BLOCK；目标 MPP 在 mpp/mpp.c 中据此选择异步线程。该线程的 enc_async_wait_task 走 rc_hal_end 和任务完成路径，没有调用普通线程的 rc_check_reenc。先前仅凭两次读回和成功的 rk546 不能归因于实际重编码。
* 在独立 ffmpeg-retry-owner 构建树中，仅在显式请求重试时把输入 timeout 改成 MPP_TIMEOUT_BLOCK。相同命令进入普通线程，重编码检查命中 1 次，输出 0 帧，FFmpeg 返回 187。第二次跟踪 PID 2816984 复现；另一次 PID 2818231 报原始错误 Failed to get key input frame from packet meta: -1。现有 FFmpeg 使用该输入帧标记 buffer 并释放持有关系。改变工作线程同时改变输入完成与回收契约。阻塞式输入也需验证可中止性。未把该诊断性改动纳入项目补丁。

该结果将后续修复限定在真正执行重编码并支持有界输入完成、取消和回收的适配路径，不能继续把 max_reenc_times 读回作为已发生重编码的证据。本轮未产生测试媒体；目标机既有候选库和 Windows 依赖保持原状。

## rk550 输入任务归还与实际重试

目标 MPP 普通 mpp_put_frame 成功路径在 enqueue 后等待并取回输入任务，读取 KEY_INPUT_FRAME 并断言为原帧。隔离 FFmpeg 仅为显式请求重试的普通模式在 encode_put_frame 成功返回后释放该帧的缓冲占用；普通模式取包时使用该输入任务的归还通知。非阻塞模式继续依赖原有输出包元数据。诊断候选库 SHA-256 为 561eeac980657421bb25d8a05430a0a1d2e16b36e76d50cac76d08aa9995b3ec，仍使用阻塞输入；不作为发布依赖。

沿用本页 FFmpeg 命令加载 ffmpeg-retry-owner/libavcodec，第一轮 PID 2831275 成功输出 60 帧，普通编码工作线程命中 1 次，rc_check_reenc 和 rc_hal_start 各 60 次，reenc_calc_vbr_ratio 0 次。另一次仅把 -frames:v 改为 1800，PID 2853223 返回 0，普通线程 1 次、异步线程 0 次、重试倍率计算 28 次、硬件启动及重试检查各 1828 次。说明该输入完成处理使普通线程能够实际多次执行编码。此诊断未测取消，不能证明输入等待有界。

真实四源采用 [rk531](realtime-composition-rk531-validation.md) 的命令与目标脚本，标识替换为 rk550，并仅在目标 realtime CLI 命令前加 LD_LIBRARY_PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry-owner/libavcodec:$LD_LIBRARY_PATH。执行 nohup bash acceptance/rk550/run.sh >acceptance/rk550/runner.log 2>&1 &。CLI 2836503、监控 2836505、VLC 35904、源 2836501、2836502、39456、19468。VLC 快照 02101 显示四格。CLI 在首段自然退出 1；序号 41493 的发送调用起点 46235332751 ns，原最晚提交 46235338130 ns，完成 46235403627 ns，迟 65497 ns；前后视频帧 1259 和 1260 为 35505、338259 字节。记录保留实际提交超期。重入脚本及重入探针未启动；测试终止后按 PID 清理仍在运行的输入，目标源退出 255。RSS 峰值 56740 KiB，ps 累计平均 CPU 峰值 151%。末次漂移记录 filtered_phase_ns=13605、filtered_frequency_ppm=0。对 VLC 录制执行 ffprobe -v error -count_packets -show_entries stream=codec_name,duration,nb_read_packets -of csv=p=0，AAC 1805 包、41.841478 秒，H.264 1257 包、41.812800 秒。本轮未到断流与重入阶段，没有判为通过。

## rk575 后复核有限等待的输入所有权

在目标机的 mpp-lineage/mpp/mpp.c 中，初始化时非阻塞输入进入异步编码线程，正超时值进入普通编码线程。普通 mpp_put_frame 在取得空闲输入任务前和成功 enqueue 后各用同一个 mInputTimeout 等待一次。后一次等待开始前清空 mInputTask；负返回直接到 RET，只有成功 dequeue 才能读 KEY_INPUT_FRAME 并核对归还帧。mpp/base/mpp_task_impl.c 的 _mpp_port_poll 在正超时下调用 mpp_cond_timedwait，队列仍空时可返回 MPP_NOK。两次等待可给出同一返回值，前者尚未接受帧，后者已经接受。即使两次均为有限等待，也不能据此证明整个调用满足同一个绝对截止时间。

目标机 ffmpeg-retry-owner/libavcodec/rkmppenc.c 把 encode_put_frame 的 MPP_NOK 映射为 EAGAIN，仅在调用成功时按已完成输入回收缓冲。单纯用有限超时替代 BLOCK 会丢失“已提交、尚未归还”的区别；调用方重试同一帧可能重复提交。另一条异步路径 try_proc_processing_task 在 enc_async_wait_task 返回后将任务置回 TASK_IDLE；后者在 HAL 完成后执行 rc_frm_end 并发布输出包。直接加入 rc_check_reenc 也不能替代普通路径的重编码循环、后继参考帧处理和任务回收。本轮为目标机源码核验，未在真实流中触发此超时，也未修改依赖。

可验证的适配边界是分开取得任务、提交、等待归还三个阶段，提交成功后保留原帧与任务身份，等待超时只重查归还；取消需证明在硬件释放引用后才可回收。普通线程执行重试后的帧大小仍须在原规格四源链路测量。

## rk576 相同源的两种编码线程实测

在目标机项目目录运行以下对照。dep=$PWD/out/dependency-work，ff=$dep/prefix-ffmpeg-cancel-20261118/lib，mpp=$dep/prefix-mpp-cancel-eos-20261118/lib，d=acceptance/rk576-rc。v 依次为 ffmpeg-retry 和 ffmpeg-retry-owner。逐进程 /proc/PID/maps 确认实际 libavcodec.so.62 来自对应目录。

```bash
LD_LIBRARY_PATH="$dep/$v/libavcodec:$ff:$mpp:/opt/mt-tools/gcc-12.4-native/lib64" "$dep/prefix-ffmpeg-cancel-20261118/bin/ffmpeg" -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -vf format=nv12 -c:v h264_rkmpp -rc_mode VBR -b:v 8M -maxrate 12M -bufsize 400k -g 60 -super_frame_retry_bits 800000 -f framecrc "$d/$v.crc"
```

| 逐包指标，1280×720p30、两轮均 3600 包 | 当前异步路径 | 普通线程实验路径 |
|---|---:|---:|
| PID / 自然退出 | 3941419 / 0 | 3950162 / 0 |
| 最大单包字节（PTS） | 283204（3000） | 287546（3000） |
| 最大相邻两包字节（后一包 PTS） | 323434（3000） | 344027（1021） |
| 超过 100000 字节的包数 | 92 | 77 |
| 超过 150000 字节的相邻包对数 | 189 | 151 |
| 编码负载总字节 | 136312136 | 135175509 |

按 framecrc 的 size 列统计，配对按输出顺序滑动一个包。在本次固定源上，普通线程候选降低了超过阈值的次数，但最大单包和最大相邻包对均更大。即使解决其有限等待与输入归还问题，仅切换该候选仍不能提供 planner 所需的突发硬上界。没有据此更新目标机运行依赖。该诊断单独测编码器输出，不承担四源重入和选定音频的验收。

### 原生超帧模式和渐进刷新

目标机 mpp-lineage 的 inc/rk_venc_rc.h 列出 NONE、DROP、REENC 三个有效超帧模式。mpp/codec/rc/rc_model_v2.c 的 check_re_enc 先检查重试次数；达到 max_reencode_times 就返回 MPP_OK，随后才调用 check_super_frame。因此该阈值不会作为“最后一次仍超限则拒绝发布”的后置条件。DROP 遇超限会设置正常丢帧且 drop_gap=0，无法保持要求的连续帧输出。这与 rk576 普通路径仍交付超过 100000 字节的包一致；统计没有记录每个峰值帧的实际重试次数。

目标 FFmpeg 还暴露 intra_refresh、refresh_mode、refresh_num，可按宏块行或列分摊帧内刷新。此项改变随机接入语义：现有 MediaEncoderRandomAccessAdapter 在打开 RKMPP 编码器后检查 intra_refresh，启用时无法出具按 GOP 长度给出的自然 IDR 间隔证据；Windows NVENC 也有相应检查。它同时没有逐帧字节硬上界。不能直接用它替换已有 GOP 60 合屏配置。以上为目标机源码和共享 planner 的核验，本轮未改变编码配置。
