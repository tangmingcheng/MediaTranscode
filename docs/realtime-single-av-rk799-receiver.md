# RK799 单源 H.264/AAC RTP 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 接收结果

Windows 接收机启动前确认 UDP 42868 与 TCP 42870 空闲。VLC PID 34504 启动后拥有这两个端口。源自然退出、CLI 退出后，以 PID、命令行、RC 端口归属核实实例，通过 RC 依次发送 stop、quit。接收进程退出，录像大小 142865336 字节。

~~~powershell
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk799-vlc.log --extraintf=rc --rc-host=127.0.0.1:42870 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk799-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk799-received.ts}}" --sout-keep rtp://@:42868' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
~~~

## 画面连续性

接收 H.264 视频 3840×2160，3573 个可解码帧，视频流时长 119.006667 秒，AAC 时长 119.041689 秒。实时 VLC 报告两次 picture is too late，分别迟显 53、20 ms。3573 个视频包的 PTS 排序后，90 kHz 时基的相邻间隔最小 1229、中位 3000、最大 4205，即 13.66、33.33、46.72 ms。未排序的包次序中有一次 PTS 回退。

将原片与接收录像分别按解码顺序缩到 64×36 灰度，按原片相似帧定位，并用低运动段前后各 12 帧联合校准偏移。对于连续至少 6 个帧间隔、相邻输出平均绝对灰度差低于 0.255/255 的片段，检出 30 段。其中 2 段与原片运动明显不一致。

| 输出帧（从 0 起） | 长度 | 原片对应相邻帧平均 / 最大绝对灰度差（255 级） |
|---|---:|---:|
|1800–1814|14 个间隔，约 0.47 秒|0.926 / 2.830|
|1815–1830|15 个间隔，约 0.50 秒|3.288 / 21.510|

两段都在约第 60 秒，输出短时持帧；其中原片发生明显场景变化。其余 28 段对应原片的平均差均不高于 0.212。录像不能单独定位异常发生在输入、转码、传输或接收哪一段。FFmpeg 在导出 rawvideo 时对输出流报告非单调 DTS；逐帧内容使用 passthrough，PTS 独立从 TS 包读出。

~~~text
ffprobe -v error -select_streams v:0 -show_entries packet=pts -of csv=p=0 composition-rk799-received.ts
ffmpeg -loglevel error -threads 8 -i FILE -map 0:v:0 -an -vf scale=64:36:flags=area,format=gray -fps_mode passthrough -f rawvideo -
D:/VideoLAN/VLC/vlc.exe --no-one-instance -I dummy --ignore-config --no-media-library --vout=dummy --avcodec-hw=none --no-audio --video-filter=scene --scene-format=png --scene-ratio=1 --scene-width=480 --scene-replace --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk799-verify --start-time=59 --stop-time=61 --play-and-exit file:///D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk799-received.ts
~~~

FILE 分别为本轮接收录像与 test-continuous-120s.mp4。离线 VLC 原生快照为 480×272，亮度范围 1–207。该单帧只证明可解码画面；持帧判定来自连续帧对照。本轮画面连续性验收未通过。
