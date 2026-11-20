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
