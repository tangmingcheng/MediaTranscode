# RK744 四源所选音视频重入实测

使用 RK738 的 Release 和相同 run.sh、FFmpeg、VLC 命令，将标识 rk738 改为 rk744。CLI PID 445091、目标机源 445089/445090、监控 445093/445094；Windows 的源 23804/17112、VLC 35932。在发送端确认选中源 PID 23804 为 ffmpeg 后停止，此时 VLC 已录制 25107964 B；重入发送进程 6988，命令见下。所选 audio_video 时钟组进入 generation=2 后重新 locked=1。两个目标机源自然退出 0。

VLC 录制 187821776 B、17 张原生帧图。每格在 31×19 个内部格点取 RGB 均值范围。00601 的四格均有内容；00901 和 01201 左下格所有采样为黑，其余格仍有内容；01501、01801、02101 左下格恢复非黑。录制音频离线 silencedetect（-55 dB、最短 1 秒）在 22.932630–42.162109 秒检测到静音。用 8 kHz 单声道解码，将 2 秒片段对原始 120 秒媒体做归一化互相关；录制第 12/46/54/62 秒对应源位置 12.30575/6.0495/14.0495/22.0495 秒，相关系数 0.9981/0.9997/0.9981/0.9993，支持所选源重新起播后的内容恢复。49 条 filtered_phase_ns 为 9070–11338。单核口径 CPU 平均 147.18%，峰值工作集 55689216 B，droppedBuffers=0。

本轮整体验收 FAIL。约 159 秒时 CLI 自然退出 1：Datagram GBRA reservation misses its immutable completion deadline，sequence=153686。没有取得全源失联后的连续全黑静音证据。离线 PCM 分析时出现非单调 DTS 告警，ffprobe 复核 VLC 转封装 TS 确有早期 DTS 回退：音频包 47（零基）1.468111→1.416000 秒，视频包 30 1.366656→1.324678 秒；发生在重入之前，尚未区分发送端与 VLC 转封装。不能用相位 telemetry 或波形相关代替时间戳连续性验收。

```powershell
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -vf "drawtext=fontfile=''C\:/Windows/Fonts/consola.ttf'':text=''frame=%{frame_num} pts=%{pts}'':fontsize=48:fontcolor=white:box=1:boxcolor=black:x=16:y=16" -c:v h264_nvenc -rc cbr -b:v 8200k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk744-reentry.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk744-reentry.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
```
