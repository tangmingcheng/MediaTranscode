# WIN806 四源 H.264/HEVC RTP 至 H.264 3840×2160p30、AAC 双声道 TS/RTP 接收记录

Windows T-ROG 回环。启动前端口空闲，启动后 VLC PID 13092 绑定 RTP 42870 与 RC 42872。VLC 播放并重封装录像；原生取帧在离线回放进行。两轮源均结束后保留末次黑场，再确认进程身份，经 RC stop、quit 结束接收。录像 273862984 字节。

~~~text
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win806-vlc.log --extraintf=rc --rc-host=127.0.0.1:42872 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-win806-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win806-received.ts}}" --sout-keep rtp://@:42870' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
D:/VideoLAN/VLC/vlc.exe --no-one-instance -I dummy --ignore-config --no-media-library --vout=dummy --avcodec-hw=none --no-audio --video-filter=scene --scene-format=png --scene-ratio=1 --scene-width=480 --scene-replace --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-win806-verify-S --start-time=S --stop-time=E --play-and-exit file:///D:/Code/MyCode/MediaTranscode/out/acceptance/composition-win806-received.ts
~~~

快照参数 S/E 分别为 20/23、126/129、170/173、273/276 秒。首轮和第二轮快照的四格亮度标准差分别为 [13.7,16.2,16.1,16.1]、[24.1,19.0,18.4,23.7]，两次全失源快照的亮度范围均为 [0,0]。实时 VLC 记录一次迟显 45 ms。

## 解码、音频和逐格运动

视频 H.264 3840×2160、282.840078 秒，共 8488 帧；AAC 44100 Hz 双声道、282.858544 秒，共 12185 包。音视频分别使用 FFmpeg -v error -xerror -threads 8 严格解码，均退出 0；输出到 null 时有非单调 DTS 提示。按呈现顺序排序后的 PTS 间隔（最小/中位/最大，90 kHz 时基）分别为视频 959/3000/3460、音频 690/2090/2550。本轮接收测量来自 VLC 录像。

逐格降采样、原片对齐及低运动检测沿用 [RK803 接收记录](realtime-composition-rk803-receiver.md)，替换输入为 composition-win806-received.ts。全屏黑场为 [3599,4096)、[7792,8488)。首轮四格匹配原片偏移分别 +1、+61、+61、+60 帧，第二轮按重入窗口起点计算分别 −52、+31、+19、−7 帧。已匹配的、持续至少六个帧间隔的低运动区段，对应原片平均亮度变化最高 0.229/255，未发现有效源仍明显运动而输出额外冻结。第二轮 5 个过渡区段未能在原片时间范围完整匹配，低于约 200 ms 的短顿未由该方法充分覆盖。

−60 dB、至少 1 秒的静音区间仅两段：117.877664–136.828571 秒和 255.828254–282.858549 秒。首次静音后重入有声，末次静音延续至输出结束。该项不单独证明持续音画同步。
