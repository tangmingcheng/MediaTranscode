# W657 Windows 四源 H.264/HEVC RTP 至 3840×2160p30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP

当前工作树 HEAD 为 98c1b2ad，含 6c3165b1 画布覆盖修复，VS2026 Release clean-first all-target 成功。构建包含工作树已有未提交改动；Windows 为本机回环、CUDA/NVENC，RK656 为双机网络、RGA/RKMPP。执行 [W614 的完整命令](realtime-composition-w614-validation.md)，将 w614 替换为 w657，CLI 路径改为 D:/Code/MyCode/MediaTranscode/out/build/x64-release/media_transcode_realtime_video_cli.exe，宽高改为 3840、2160，保留 50 Mbps 出口和 100 ms 驻留。首轮源 PID 38804/11392/16416/28996、重入源 1068/27540/2772/36412，八源均自然退出 0。CLI 35724 在第二次全黑后经 W614 引用的独立控制台 Ctrl+C 正常退出 0，VLC 37632 由 RC quit 关闭。

VLC 原生 3840×2160 快照：301 帧四格亮度标准差 14.83/20.18/20.71/17.48；3601 帧四区均值与标准差均为 0；4501 帧四格为 15.21/20.04/25.36/17.35；8701 帧四区标准差均为 0。FFprobe 确认 4K H.264 30/1 和 AAC 44100 Hz 双声道。录制 319.25 秒，以 W614 的 silencedetect 命令检出 115.339887–143.429887 秒及 261.050680–319.246780 秒静音，重入后音频恢复。关联画布记录 black_count=0、tile_count=4、同步批完成 5.669500 ms。CLI 的 workerErrors=0、deadline_misses=0，末次 filtered_phase_ns=11337，平均整机 CPU 1.781443%，峰值工作集 424382464 B。

本轮 Windows realtime CLI 完成四源两轮音画功能验证。未抓取发送侧出线数据，不能证明服务曲线或两个平台之间的唯一因果差异；尚无 RKMPP 同规格通过记录。
