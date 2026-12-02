# RK803 四源 H.264/HEVC RTP 至 H.264 3840×2160p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 的 Windows 接收对照

接收端 192.168.96.122。VLC PID 35700，dumpcap PID 37240。UDP 42860、TCP 42862 启动前空闲，启动后属于该 VLC。两轮结束后复核身份，通过 RC stop、quit 关闭播放器，向抓包控制台发送 Ctrl+C 收尾。

~~~text
D:/Wireshark/dumpcap.exe -i \Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086} -s 0 -f "udp and dst host 192.168.96.122 and dst port 42860" -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk803-recv.pcapng -a duration:900
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk803-vlc.log --extraintf=rc --rc-host=127.0.0.1:42862 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk803-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk803-received.ts}}" --sout-keep rtp://@:42860' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
D:/VideoLAN/VLC/vlc.exe --no-one-instance -I dummy --ignore-config --no-media-library --vout=dummy --avcodec-hw=none --no-audio --video-filter=scene --scene-format=png --scene-ratio=1 --scene-width=480 --scene-replace --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk803-verify-S --start-time=S --stop-time=E --play-and-exit file:///D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk803-received.ts
~~~

原生快照离线执行，S/E 依次为 20/22、130/132、170/172、275/277 秒。两个有源阶段快照四格的灰度标准差分别为 [13.5,23.9,23.8,24.8] 和 [15.5,15.5,21.9,18.9]，两个全失源阶段快照全帧亮度均为 0。

## 线端字节及完整性

网卡捕获 250102 个完整 RTP 包，捕获丢弃 0。PT 33、SSRC 1120587820，按到达顺序校验跨回绕序号全连续。按 UDP/RTP 首部长度提取负载，校验每个 188 字节 TS 包同步字并依序拼接。完整 TS 为 303349844 字节，SHA-256 为 b921b49f90769d3bc9faa1fde244e9928354c327508e5c5e7db16d0bda94e3ea。其前 303333676 字节 SHA-256 为 5c697fb696813308db5e16d91c994d75309336b2d27298d5cbfa54799d4927d8，与目标机发送抓包的完整内容一致。接收端多出末尾 16168 字节。

VLC 录像为 302267152 字节。分别严格解码线端 TS 和 VLC 录像的 H.264、AAC，四次均退出 0。VLC 录像导出到 null 时曾提示非单调 DTS；线端视频呈现间隔固定 3000/90000 秒。RK802 的损坏 I 帧未复现。

|介质|视频帧|音频包|排序后视频 PTS 间隔（最小/中位/最大）|排序后音频 PTS 间隔|
|---|---:|---:|---|---|
|接收网卡 TS|8766|12584|3000/3000/3000|2089/2090/2090|
|VLC 录像|8757|12572|959/3000/4523|690/2090/3613|

上述 PTS 间隔单位为 90 kHz 时钟刻度。实时 VLC 报告一次迟显 45 ms。

## 失源、重入和画面冻结

两份 TS 均逐帧缩至 128×72，逐格与 64×36 原片按 [RK802](realtime-composition-rk802-receiver.md) 的方法比较。线端全屏黑场区间 [3595,4144)、[7898,8766)，VLC 的尾黑场止于第 8757 帧，前面区间一致。有效画面中连续至少 6 帧间隔低运动区间对回原片，已匹配区间的原片平均运动量最高 0.236/255，未检出明显额外冻结。第二轮以每格首个有内容帧为基准重新校准，匹配原片相对全局重入帧的偏移依次为 +31、+30、−112、−154 帧。格 1、2 在原片最后一帧后仍有失源过渡；原片结束后的额外持时不纳入正常有效流冻结统计。低运动检测不排除更短的微顿。

音频静音阈值 −60 dB、持续至少 1 秒。接收网卡静音 119.789637–142.849025、261.844308–292.199909 秒；VLC 录像静音 119.714014–142.774104、261.768367–291.844694 秒。两者均在首个静音段后恢复有声，末次失源后静音持续至结尾。

~~~text
ffmpeg -v error -xerror -i FILE -an -f null -
ffmpeg -v error -xerror -i FILE -vn -f null -
ffmpeg -hide_banner -nostats -i FILE -vn -af silencedetect=n=-60dB:d=1 -f null -
ffprobe -v error -select_streams v:0 -show_entries packet=pts -of csv=p=0 FILE
ffprobe -v error -select_streams a:0 -show_entries packet=pts -of csv=p=0 FILE
ffmpeg -v error -threads 8 -i FILE -map 0:v:0 -an -vf scale=128:72:flags=area,format=gray -fps_mode passthrough -f rawvideo -
~~~

FILE 分别为 composition-rk803-wire.ts 和 composition-rk803-received.ts。
