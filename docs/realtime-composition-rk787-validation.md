# RK787 四源 4K30 合屏 C 入口双轮验证

生产版本 9e6b081e。四路 H.264/HEVC RTP 输入，经 RKMPP 合屏输出 H.264 3840×2160p30 VBR 8–12 Mbps 和 AAC 192 kbps，封装 MPEG-TS/RTP。源及构建环境沿用 [RK786](realtime-composition-rk786-validation.md)，本轮目录改为 rk787。目标机执行 `./sample 192.168.130.229 192.168.96.122 42852`，VLC RC 端口 42854。两轮各发送同一完整 120 秒原片。首轮目标源 PID 1287558、1287559，Windows 源 14120、34248。第二轮分别为 1298216、1298217 和 1864、13196。源退出码均为 0。

C 示例 PID 1287560。第二轮失源后主动结束观察，发送 TERM，示例退出码 0。末次快照 elapsed_ms=267449，state=4，completion=2，worker_errors=0，RSS 82493440 字节，整机口径 CPU 19.480%。该快照只代表结束时的资源使用。

VLC PID 35432 接收并录制。逐格把输出降采样到与原片相同的灰度尺寸，分别定位两轮对应帧。7826 个输出帧中全黑区间为 [3582,4064) 和 [7762,7826)。四格分轮锚点的相关系数中位数为 0.9968–0.9969。在连续至少 6 帧的低运动区间检查中，未检出原片仍明显运动而合屏画格冻结的区段。VLC 报告一次迟显 47 ms。低运动内容和不足 6 帧的短顿仍是此判别方法的限制。

录制音轨为 AAC LC、44100 Hz、双声道。离线执行 `ffmpeg -hide_banner -nostdin -nostats -i composition-rk787-received.ts -map 0:a:0 -af silencedetect=n=-60dB:d=1 -f null -`。仅检出 119.295556–138.222857 秒与 257.220317–260.800748 秒两段静音。第一段后恢复有声，第二段持续至接收结束。

双端完整抓取 HEVC 的 RTCP（目标 UDP 61051），发送端 dumpcap PID 18368，接收端 tcpdump PID 1285278。两轮 SSRC 分别为 3420344363、2044877182，各 25 个 SR。双方按抵达顺序计算 NTP、RTP 时间戳及发送包数、字节数的摘要，每轮两端相同，均无 NTP 回退。本轮未重现 RK786 的错误，其原因仍待确认。

VLC 原生快照另用接收录像回放。四次执行 D:/VideoLAN/VLC/vlc.exe --no-one-instance -I dummy --ignore-config --no-media-library --vout=dummy --avcodec-hw=none --no-audio --video-filter=scene --scene-format=png --scene-ratio=8 --scene-width=960 --scene-replace --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk787-confirm-<秒> --start-time=<秒> --stop-time=<秒加2> --play-and-exit file:///D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk787-received.ts。960×544 快照在 20 秒和 165 秒均有四格内容，127 秒和 259 秒全帧亮度范围均为 0–0。
