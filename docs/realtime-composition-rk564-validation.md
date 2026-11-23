# rk564 三路 H.264、一路 HEVC RTP 转 720p30 H.264 VBR 8–12 Mbps 与 AAC 192 kbps MPEG-TS/RTP

提交 55af0d2d。RKMPP 首次增量构建链接未解析 mpp_user_data_get_data 和 mpp_frame_set_user_data，补齐现有 prefix-ffmpeg-cancel-20261118/lib 与 prefix-mpp-cancel-eos-20261118/lib 后链接成功。普通调度 realtime CLI SHA-256 0b5d111bc181f45795fe8b140bd4f824b3268ba716a79d1c34d957df1302c81c。

实际执行 [rk531 两段 Bash 和五条 PowerShell](realtime-composition-rk531-validation.md)，标识替换为 rk564，在两段脚本 LD_LIBRARY_PATH 首位加入 /home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavcodec。目标机项目下执行 nohup bash acceptance/rk564/run.sh >acceptance/rk564/runner.log 2>&1 &；四源自然结束后执行 nohup bash acceptance/rk564/reentry.sh >acceptance/rk564/reentry-runner.log 2>&1 & 并启动两路 Windows 重入源。首轮 PID 为 3470067/3470068/6820/5708，重入为 3481133/3481134/36184/9968，八次源进程均自然退出 0。VLC 37016、CLI 3470069、监控 3470071。第二次全失源后第 271 秒 CLI 仍运行；核对 /proc/3470069/cmdline 后 kill -TERM 3470069，CLI 正常响应退出 0；VLC 经 RC 42120 quit 退出。

本次四源同会话两轮画面和选源 2 音频恢复通过。VLC 快照 00301 四格亮度均值 43.5/43.5/44.8/43.6，03901 四格全黑，04501 四格恢复至 46.5/46.5/47.1/55.5，07801、08101、08401 再次全黑。对接收录制执行 ffmpeg -hide_banner -nostdin -i out/acceptance/composition-rk564-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL，静音 119.702313–139.254218 秒，第二轮后 256.925147–276.252245 秒再次静音。ffprobe 确认 H.264 1280×720 和 AAC 44100 Hz 双声道；其名义帧率字段为 359/12。按 VLC 录制的 8289 个视频包 PTS（90 kHz，范围 36000–24894131）计算平均 30.007 fps，相邻 PTS 差 328–4484 ticks。

第二代音频序号 4924 的滤后相位为 11338 ns。最终 workerErrors=0、errors=0、droppedBuffers=0，平均 CPU 为 149.523086% 单核当量、18.690386% 整机，峰值工作集 64221184 字节，受管 payload 的字节和对象均归零，graphPayloadPressureFailures=12。本次没有触发准入拒绝，不足以否定此前同规格失败。C 调用入口与发布库仍须单独验证。
