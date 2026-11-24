# RK647 四源 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 的视频聚合空档

按 [RK646](realtime-composition-rk646-validation.md) 原命令执行 bash run.sh，轮号改为 rk647，无探针和逐帧日志。两名独立审查已确认共享前缀 planner 的两处诊断现按真实调用方输出 publication_kind=media 或 maintenance。维护路径传入的截止时刻可取维护和待发 AU 两者的最小值，统一使用 publication_deadline_ns 描述过期检查的界限。仅改诊断文本，旧日志中未标类型的故障不能倒推分类。增量构建退出 0。

runner 3709030、FFmpeg 3709032/3709033/35376/33840、CLI 3709034、监控 3709041、VLC 14196。此次首错走另一分支：节点 96 视频 AU 14（11223 编码字节）ready=10328671064 ns，而 dispatch=10144148362 ns，到达复用时已过期。最后提交的是维护报文。共享前缀诊断新字段未触发。

节点 6 的 build_video 对应 cursor 13，区间 698600000510378–698600334608073 steady ns，历时 334.097695 ms；AU 14 首次编码发送开始 698600334710449 ns，仅在该区间结束后 0.102376 ms。编码调用耗时 15.807093 ms。14 次画布操作中的最大值为 16.890649 ms（cursor 9），按此上界，cursor 13 的 build_video 至少 317.207046 ms 在画布调用之外。该区间是墙钟时间，未区分线程执行、等待或被抢占。下一步定位范围是 buildVideo 中各源 epoch 快照与候选遍历/释放、payload 预约及包装，不能用正常帧的 RGA 复制时间解释这段空档。

CLI 自然退出 1，workerErrors=1，平均整机 CPU 33.266289%，峰值工作集 77533184 字节，末次 filtered_phase_ns=11338。清理目标两源退出 255，Windows 源按 PID 清理，VLC 经 RC quit，录制 0 字节，无音画及重入验收证据。
