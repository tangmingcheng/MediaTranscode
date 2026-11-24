# rk611 四源 H.264/HEVC RTP 至 720p30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 启动失败

复用 [rk610 的示例、FFmpeg、VLC 命令](realtime-composition-rk610-validation.md)，运行号替换为 rk611。目标执行 bash run.sh，示例命令为 ./sample 192.168.130.229 192.168.96.122。目标运行器 2614947、源 2614949/2614950、示例 2614951、监控 2614953；Windows 源 8416/24048、VLC 6688。

示例在 4886 ms 自然退出 1，encoded=0、worker_errors=1，末次 RSS 50130944 字节，尚无有效整机平均 CPU、音画及漂移证据。cli.log 在 09:24:50.974 记录源 0 的节点 21 MediaAvBoundReleaseExtractorNode 失败；cli-error.log 保留同一首错 A/V bound release extractor lost its initial release authorization。没有 pending_au_failure 媒体单元，此次未复现发送准入超期。测试结束后按 PID 终止 FFmpeg，目标两路各退出 255、Windows 两路各退出 -1，VLC 经 RC 42120 quit。

共享提取器先读取准备状态，再进入普通输入处理；两次快照之间若恰逢首次提交，普通输入路径能够先消费初始事务并清空准备事务，而初始输出预留仍然存在。下一次调度进入首次输出提交即丢失授权。RKMPP 实流确认了这个错误条件，具体线程交错由源码推断。修改使提取器保留预留期间等待首次提交或重新锚定，复用现有阶段通知。

取消路径在锁内取得提取器唤醒句柄，发布 Cancelled 后解锁通知。两位独立审查者复审最终两个文件均给出 PASS。RKMPP Release 全核增量构建成功；修改后的实流验证待完成。
