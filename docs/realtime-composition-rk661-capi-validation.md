# RK661 四源 RTP 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps 的 C 接口验证

目标机使用当前 Release 的 beta、realtime_application、core 三个静态库链接本机 examples/rkmpp_composition.c 和 realtime_example_arguments.h。临时副本仅将 config.output.width/height 改为 3840/2160，编译时补齐与示例同目录的参数解析头文件。可执行文件 SHA-256 为 410df2f992b7510aeb3e6bb40087e80cc47009d455e3aca01ab74d9dba6f233a。无参数调用打印用法并退出 2。

实际执行 [RK593 脚本和 Windows 的三条 FFmpeg/VLC 命令](realtime-composition-rk593-validation.md)，轮号 rk661，两路目标机源目的地址改为 192.168.130.229，出口端口 42024。脚本将 realtime CLI 命令替换为 ./example 192.168.130.229 192.168.96.122 --maximum-wire-residence-ms=100 42024 >cli.log 2>cli-error.log，后台监控相同。启动器 1185973，源 1185975/1185976，示例 1185977，监控 1185980，Windows 源 35376/3388，VLC 4940。

视频 AU 23、PTS 22，仅 7277 编码字节。截止 10883549215 ns；调度器看到视频时已晚 14.304343 ms，复用输入就绪时已晚 14.952729 ms。编码提交占用 15.157289 ms 墙钟，取包结束至复用就绪 0.749012 ms。该帧未发布任何前缀。剩余媒体 7520 TS 字节、6 报，含 RTCP 准入缺口 16.395483 ms。SDK 自行退出 1，末次 worker_errors=4、rss_bytes=69128192、cpu_machine_percent=38.911、filtered_phase_ns=11338；目标源清理退出 255。VLC 接收文件 0 字节，无快照，未验证音频或重入。

本轮故障在该帧的发送器前已经发生。给当前帧限制字节数或加速其发送无法追回编码输出前已耗尽的时间；尚不能据此排除先前帧发送背压。须追踪画布交付、编码输入排队和上一批提交的同一时钟区间。
