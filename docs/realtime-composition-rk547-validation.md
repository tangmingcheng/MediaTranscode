# rk547 正式选择与 MPP 读回

本机功能代码 949d70bf 已在目标机全核心增量构建，实际 realtime CLI SHA-256 为 1b9456e39524c741a327aa67bb450ddf4fd18690701988bac46f204e4e28a5db；目标 libavcodec.so.62 为 ab73c4c3719c26817bbe8818fa56f414354af707b26e6c104f2bb3c85434b3e7。补丁对现有 FFmpeg 开发树执行 git apply --check 成功。独立静态审查两份均通过，整链路验收未通过。

采用 [rk531](realtime-composition-rk531-validation.md) 两份脚本和五条 Windows 命令，替换运行号为 rk547；CLI 命令前加入 LD_LIBRARY_PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavcodec:$LD_LIBRARY_PATH。目标机先后执行 `nohup bash acceptance/rk547/run.sh >acceptance/rk547/runner.log 2>&1 &`、`nohup bash acceptance/rk547/reentry.sh >acceptance/rk547/reentry-runner.log 2>&1 &`。视频输出 1280×720、30 fps、H.264 VBR 8–12 Mbps，音频 AAC 192 kbps，出口 50 Mbps / 100 ms。初次四源 PID 2696268、2696269、38396、18688，均退出 0。CLI 2696270；monitor 2696272；VLC 29620；发送线程 2697531 普通调度。VLC 快照 01201 确认四格。进程 maps 指向指定 libavcodec，日志 3 次读回 rc=0、super_mode=2、I=P=800000 bit、retries=1、split=out=drop=0。

依赖单独验证执行 `ffmpeg -v info -nostdin -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -vf format=nv12 -c:v h264_rkmpp -b:v 8M -maxrate 12M -bufsize 400k -rc_mode VBR -frames:v 1 -f null -`。返回 0；增加 -super_frame_retry_bits 800000 也返回 0，两次配置事务均有有效读回；显式使用该选项且将 rc_mode 改为 CBR 则返回 234。

重入源 PID 2714044、2714045、3572、34000。前后两帧 4346、4347 有效长度 268215、181343 字节。TS 剩余工作需 12135040 ns，available=149886448448、deadline=149897690159 ns，缺 893329 ns。CLI 自然退出 1，重入源按 PID 清理。RSS 峰值 59896 KiB，ps 累计平均 CPU 最高 154%。对 VLC 录制执行 `ffmpeg -hide_banner -nostdin -i out/acceptance/composition-rk547-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null NUL`，119.700590 秒至录制结束 144.568209 秒均静音；本轮未验证第二段音频恢复和漂移。

现有阈值仅触发有限重试。目标 MPP 的 rc_model_v2.c 在分配帧目标和计算重试 QP 时另查 rc:priority。帧大小优先模式触发专用重编码倍率分支。rk547 未设置或读回 priority，不能据此认定驱动已采用这项策略。
