# rk549 重编码执行路径核验

rk547/rk548 的 MPP 配置读回显示允许重编码一次。为核实这项配置在现有非阻塞路径上是否执行，在目标板对实际加载的 librockchip_mpp.so 设置三个临时函数入口 uprobe。锁定库中的符号与偏移分别为 mpp_enc_async_thread 0xc9a80、mpp_enc_thread 0xc6cd0、rc_check_reenc 0xdc670。独立 tracefs 实例 mt_rk549 随每轮结束释放，移除本轮探针。第一次使用追加模式打开 tracefs 失败（EINVAL），改用 os.open / os.write 后完成采集。

命令为 `ffmpeg -hide_banner -nostdin -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -vf format=nv12 -c:v h264_rkmpp -rc_mode VBR -b:v 8M -maxrate 12M -bufsize 400k -super_frame_retry_bits 800000 -frames:v 60 -f null -`。使用 rk547 相同 MPP、FFmpeg 可执行程序和依赖路径。此项只检查硬件编码线程和调用次数，不计作合屏验收。

* 使用 ffmpeg-retry/libavcodec 时，PID 2806782 完成 60 帧，返回 0。两次配置读回均为 800000 bit、一次重试、关闭拆包及丢帧。三个入口命中次数依次为 1、0、0。目标 FFmpeg 在 mpp_init 前设置 MPP_TIMEOUT_NON_BLOCK；目标 MPP 在 mpp/mpp.c 中据此选择异步线程。该线程的 enc_async_wait_task 走 rc_hal_end 和任务完成路径，没有调用普通线程的 rc_check_reenc。先前仅凭两次读回和成功的 rk546 不能归因于实际重编码。
* 在独立 ffmpeg-retry-owner 构建树中，仅在显式请求重试时把输入 timeout 改成 MPP_TIMEOUT_BLOCK。相同命令进入普通线程，重编码检查命中 1 次，输出 0 帧，FFmpeg 返回 187。第二次跟踪 PID 2816984 复现；另一次 PID 2818231 报原始错误 Failed to get key input frame from packet meta: -1。现有 FFmpeg 使用该输入帧标记 buffer 并释放持有关系。改变工作线程同时改变输入完成与回收契约。阻塞式输入也需验证可中止性。未把该诊断性改动纳入项目补丁。

该结果将后续修复限定在真正执行重编码并支持有界输入完成、取消和回收的适配路径，不能继续把 max_reenc_times 读回作为已发生重编码的证据。本轮未产生测试媒体；目标机既有候选库和 Windows 依赖保持原状。
