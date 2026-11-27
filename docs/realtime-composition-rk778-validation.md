# RK778 四源 RTP 至 H.264 3840×2160p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 双轮 C 入口

使用 788342e0 的 RKMPP Release 静态库重新链接仓库 C 示例。示例副本中前两路绑定 127.0.0.1，输出 3840×2160。执行 bash acceptance/rk778/run.sh，其中 ./sample 192.168.130.229 192.168.96.122 42816 使用自动驻留预算。输入、重入及 VLC 命令沿用 [RK773](realtime-composition-rk773-validation.md)，标识 rk778，VLC 使用 rtp://@:42816、RC 42818，端口均属 37400。首轮目标源 2039492/2039493、示例 2039494、监控 2039496/2039497、本机源 39824/37540；第二轮目标源 2050981/2050982、本机 38588/33704。八个源自然退出 0。第二次全失源后示例持续输出，核实身份后 TERM 停止，退出 0。VLC 经 RC stop、quit 停止。

ffprobe -v error -show_entries stream=codec_name,width,height,sample_rate,channels -of csv=p=0 检出 H.264 3840×2160、AAC 44100 Hz 双声道。[RK777 音量检测命令](realtime-composition-rk777-validation.md)中的输入替换为 composition-rk778-received.ts。录制音频长 290.375 秒，超过一秒的静音仅见于 119.527188–154.998186 秒与 272.739977 秒至结束，对应两次停源。VLC 原生快照第 301 帧四格灰度标准差为 18.4/18.4/23.7/17.6，第 3901 帧全黑，第 4801 帧恢复为 19.7/19.7/24.7/21.1，第 8401 和 8701 帧全黑。

最终 state=4、completion=2、encoded=97448、worker_errors=0。停止请求前一次采样的整机口径平均进程 CPU 为 18.560%，采样 RSS 峰值 64647168 字节，5136384 字节 system-dma32 去重峰值 144。原始漂移相位采样最大绝对值 13606 ns。8 个源音频候选过期，最远落后 32064 个采样点，错误代际 0。本轮 C 入口双轮画面、全失源与重入、活动期无一秒以上静音通过。独立 CLI 在 RK777 出现的 2.016 秒静音仍须定位，本轮不作为 CLI 通过依据。
