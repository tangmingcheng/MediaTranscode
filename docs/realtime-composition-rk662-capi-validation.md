# RK662 四源 H.264/HEVC RTP 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP，C 接口

f74e9a92 增加固定大小的帧关联观测，两位独立审查者均通过。目标 Release 增量首次链接 CLI 缺失 mpp_user_data_unref 等符号，恢复 RK661 使用的隔离 FFmpeg、MPP 和 GCC 运行库路径后，1/1 重链接成功。重新链接 C 示例 SHA-256 为 05d5944ce95e012f663cd958d80b5dde06aac9e40b5362e014475f7575217b29。未加入 dce24bbd 的背景校验优化。

按 [RK661 全套命令](realtime-composition-rk661-capi-validation.md) 替换轮号。目标 setsid nohup bash run.sh，示例 ./example 192.168.130.229 192.168.96.122 --maximum-wire-residence-ms=100 42024。启动器 1255284、目标源 1255287/1255288、示例 1255289、监控 1255291、Windows 源 37520/34728、VLC 38036。首个视频 AU 序号 1，349843 编码字节。规范帧创建至编码器出队 7.790845 ms，出队至首次成功送帧调用开始 1.672155 ms，调用墙钟 27.286479 ms。取包结束至调度输出创建 47.088370 ms，含合法的调度等待。复用就绪比 emit 晚 23.571335 ms，距离 dispatch 仍有 76.428665 ms。没有复现 RK661 的小帧进入复用时已经超期。

首错为发送器节点 102、第 262 报。前报完成和服务间距将最早提交约束至 3517385076 ns，该报最晚可提交时刻为 3517170940 ns，两者差 0.214136 ms。示例自行退出 1，末次报告 worker_errors=2、rss_bytes=55435264、cpu_machine_percent=41.884，filtered_phase_ns=13606。目标源清理退出 255，VLC 经 RC quit，接收 0 字节。新观测在实流中可读，本轮四源功能、音频和重入未通过。
