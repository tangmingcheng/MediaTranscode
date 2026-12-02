# RK808 新解包独立 CLI 四源 H.264/HEVC RTP 至 H.264 3840×2160p30、AAC 双声道 TS/RTP 接收记录

接收端 192.168.96.122，VLC PID 19360，dumpcap PID 32692。启动后核实 RTP 42878、RC 42880 归属，双轮结束后确认进程身份，经 RC stop、quit 和抓包控制台 Ctrl+C 完成落盘。

~~~text
D:/Wireshark/dumpcap.exe -i \Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086} -s 0 -f "udp and dst host 192.168.96.122 and dst port 42878" -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk808-recv.pcapng -a duration:900
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk808-vlc.log --extraintf=rc --rc-host=127.0.0.1:42880 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk808-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk808-received.ts}}" --sout-keep rtp://@:42878' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
D:/VideoLAN/VLC/vlc.exe --no-one-instance -I dummy --ignore-config --no-media-library --vout=dummy --avcodec-hw=none --no-audio --video-filter=scene --scene-format=png --scene-ratio=1 --scene-width=480 --scene-replace --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk808-verify-S --start-time=S --stop-time=E --play-and-exit file:///D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk808-received.ts
~~~

离线快照 S/E 取 20/23、125/128、170/173、272/275 秒。20 和 170 秒的四个画格均有内容，标准差分别为 [14.1,13.8,13.8,13.7] 和 [19.0,19.0,16.2,13.7]，两次失源的快照均为全黑。实时 VLC 一次迟显 45 ms。

## 接收与严格解码

网卡共捕获 249221 个完整 RTP 包（PT33、SSRC 1428900885），序号全连续，捕获丢弃 0。按到达顺序提取负载，核验 TS 同步字得到 303736560 字节，SHA-256 为 6669b98e4ceadd5880cb172e2e6524d33c6c0aec669be2d83e8220b280f9a319。VLC 录像 302705944 字节。H.264 3840×2160、280.066667 秒，AAC 44100 Hz 双声道、280.055867 秒。线端和录像分别严格解码音视频，四次均退出 0。录像输出至 null 时有非单调 DTS 提示。

|数据|视频帧|音频包|排序后视频 PTS 间隔最小/中位/最大|排序后音频 PTS 间隔最小/中位/最大|
|---|---:|---:|---|---|
|网卡 TS|8402|12061|3000/3000/3000|2089/2090/2090|
|VLC 录像|8393|12049|959/3000/4714|690/2090/3804|

PTS 间隔单位为 90 kHz 刻度。解码命令与数据对照沿用 [RK803](realtime-composition-rk803-receiver.md)，替换文件前缀为 rk808；严格解码使用 8 个解码线程、2 个滤镜线程。

## 画格、失源及音频恢复

按两轮每个画格实际首次可见帧校准原片，首轮四格偏移 +30、+6、+6、+4；第二轮从第 4096 帧开始，首次可见帧分别 0、0、110、214，对齐偏移 +30、+30、−80、−154。两份文件结果相同。首轮完全黑场 [3610,4096)，末次黑场 [7865,各自结尾)。已匹配有效源的低运动区段内未检出约 200 ms 以上额外冻结。首轮右下格轮内帧 3600–3609 已超原片末尾，第二轮右下格 3753–3768 经校准相当于原片第 3599 帧起；两段均处于源结束过渡，不能据强行向前寻找相似画面判定有效源卡顿。另有 6 个第二轮边界低运动段在原片内不能完整匹配。本方法不排除较短微顿。

网卡 AAC 静音为 119.789569–140.202086 和 259.193673–280.055873 秒；录像对应 119.713447–140.126259 和 259.117732–279.700748 秒。第一次静音后恢复有声，两次全失源均有黑场、静音及持续输出。
