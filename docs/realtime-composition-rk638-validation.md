# RK637–638 四源 C 接口复验

RK637 用 GCC C11 -Wall -Wextra -Werror 编译当前示例，重新链接目标机 Release 的 beta、realtime application 和 core 静态库。两轮调用均为 ./sample 192.168.130.229 192.168.96.122 --maximum-wire-residence-ms=100 42024。bash run.sh 和 bash reentry.sh 的源流、VLC 与监控命令沿用 [RK636](realtime-composition-rk636-validation.md)，应用替换为上述 C 示例。输出 H.264 1280×720 30 fps VBR 目标/最小 8 Mbps、最大 12 Mbps，AAC 192 kbps 经 MPEG-TS/RTP 发送，出口 50 Mbps。

RK637 的目标机源 3481686/3481687 发往 127.0.0.1，与示例绑定地址不同。示例 3481688 在 stage=3、error=10 探测超时，matching_rtp_packets=0，退出 1。两本机源 39552/39384 和 VLC 24676 清理，目标机源清理退出 255。此轮未进入编码和发送。

RK638 修正两目标机源目的地址为 192.168.130.229，端口仍为 61030、61040。runner 3487647、源 3487649/3487650、示例 3487651、监控 3487653、Windows 源 37288/33888、VLC 16636。第 601 帧 VLC 快照四格灰度标准差 20.21/20.21/28.53/20.18。

首轮四源自然退出 0，第 3901 帧全黑。重入 runner 3499069、目标源 3499071/3499072、Windows 源 40024/13428。第 4501 帧仍全黑。示例自然退出 1。节点 102 的 sequence=121286 在调用 socket 之前触发 TrySubmit 超期。物理间距决定最早提交 147182623354 ns，最迟提交 147182636326 ns，只有 12972 ns 余量。等待请求 196834 ns，等待返回比目标晚 85504 ns，接口墙钟耗时 271255 ns；提交前检查 147182713816 ns，超限 77490 ns。deadline_misses=1，writable_waits=0，上一报文服务耗时 216960 ns，原协议完成期限 147182853286 ns。该报文未尝试 sendmmsg。此证据定位等待迟醒与窄窗口，无法单凭该次运行区分调度和定时器贡献。

C 快照 elapsed_ms=147295，encoded=48089，worker_errors=2，RSS 60420096 字节，平均占整机 CPU 19.974%，末次 filtered_phase_ns=11338。停止残留重入源，目标机两路退出 255，VLC 经 RC quit。接收录制 142.92 秒；同 RK636 的 FFmpeg silencedetect 测得 119.683016–142.916757 秒静音至文件结束。此次 C API 重入失败，未打包。
