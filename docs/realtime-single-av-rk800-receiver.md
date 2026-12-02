# RK800 单源 H.264/AAC RTP 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 接收记录

Windows VLC PID 37472。启动前 UDP 42868、TCP 42870 均空闲，启动后两者归属该 PID。源与 CLI 退出后核验进程身份，经 RC stop、quit 结束接收。录像 143076460 字节。接收及离线原生快照命令如下。

~~~text
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk800-vlc.log --extraintf=rc --rc-host=127.0.0.1:42870 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk800-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk800-received.ts}}" --sout-keep rtp://@:42868' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
D:/VideoLAN/VLC/vlc.exe --no-one-instance -I dummy --ignore-config --no-media-library --vout=dummy --avcodec-hw=none --no-audio --video-filter=scene --scene-format=png --scene-ratio=1 --scene-width=480 --scene-replace --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk800-verify --start-time=59 --stop-time=61 --play-and-exit file:///D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk800-received.ts
~~~

## 第 60 秒及全片连续性

收到 3571 个 H.264 3840×2160 帧，视频流长 118.941878 秒。按 [RK799](realtime-single-av-rk799-receiver.md) 的 64×36 灰度比较方法，以待核对片段前后各 12 帧校准原片偏移，搜索范围 ±80 帧。第 1790–1849 帧分成连续 10 帧的窗口，六窗均匹配原片同帧，偏移 0，对应原片 59.667–61.633 秒。第 1800、1810、1820、1830 帧开始的四窗平均帧间灰度差为 1.226、3.574、1.409、2.206（255 级），RK799 的两段额外持帧均未复现。全片 30 段低运动样本（至少 6 个连续帧间隔，平均相邻亮度差均低于 0.255），对应原片平均帧差最高 0.203，本轮无明确的额外冻结段。未覆盖的源尾帧及更短的短顿仍不能据此判定。VLC 离线快照 480×272，灰度范围 1–244。实时播放器报告两次迟显，57、24 ms。

## 时序和音频

视频包 3571 个，按呈现顺序排序后，间隔最小/中位/最大分别为 1320/3000/3962 个 90 kHz 刻度。音频包 5127 个，对应 679/2090/3052 刻度。两流原始包顺序各有一次 PTS 回退。AAC 44100 Hz、双声道，流时长 118.973900 秒。silencedetect 未报告持续至少 1 秒、低于 −60 dB 的静音。近结尾处 AAC 解码器报告 decode_band_types: Input buffer exhausted before END element found，严格解码退出 −1094995529；错误行旁的成功解码帧位于 118.881043、118.904263 秒。此处日志不能确定损坏来源。原片音频存在重复片段，按全片相关性单独匹配不能唯一确定音画偏移，本轮未证明持续 A/V 漂移达标。接收音频完整性未通过。

~~~text
ffprobe -v error -select_streams v:0 -show_entries packet=pts -of csv=p=0 composition-rk800-received.ts
ffprobe -v error -select_streams a:0 -show_entries packet=pts -of csv=p=0 composition-rk800-received.ts
ffmpeg -loglevel error -threads 8 -i FILE -map 0:v:0 -an -vf scale=64:36:flags=area,format=gray -fps_mode passthrough -f rawvideo -
ffmpeg -hide_banner -nostats -i composition-rk800-received.ts -vn -af silencedetect=n=-60dB:d=1 -f null -
ffmpeg -v error -xerror -i composition-rk800-received.ts -vn -af anull -f null -
ffmpeg -v info -i composition-rk800-received.ts -vn -af ashowinfo -f null -
~~~

FILE 分别为本轮录像和连续 120 秒原片。
