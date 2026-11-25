# RK675 四源 4K30 协议激活校验实流复验

媒体代码 54484900。四源与 [RK673](realtime-composition-rk673-validation.md) 相同，目标 run.sh 和 Windows FFmpeg/VLC 命令仅改编号为 rk675，未启动 trace.py，未修改亲和性。目标执行 setsid nohup bash run.sh </dev/null >runner.log 2>&1 &。H.264/H.264/H.264+AAC/HEVC RTP 至 3840×2160p30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP，50 Mbps、100 ms。启动命令 PID 1796666，目标源 1796674/1796675、CLI 1796676、监控 1796678；Windows 源 14936/7256，VLC 29240。

首视频头与首音频头到达主时钟的读数分别为 6152994686 和 6178097110 ns，音频晚 25.102424 ms。初次协议激活通过后，首视频 AU 422925 B（sequence 1）在 emit 后 12.404834 ms 复用就绪。其三个已发布前缀均完成提交，发布到协议提交累计 70.565442 ms。节点 FileMuxNode 在 pending_media 准入失败，尾部 96820 TS 字节、74 报，媒体 15.964800 ms、控制预留 0.015360 ms，缺口 1.593812 ms。此结果覆盖正常首次协议激活及其后的前缀提交，尚未覆盖重入事件或旧代拒绝。

CLI 自行退出 1，workerErrors=1，短程进程平均整机 CPU 36.140683%，峰值工作集 73416704 B，末次 filtered_phase_ns=15874。VLC 经 RC quit，录制为 0 字节，无音画或重入验收。
