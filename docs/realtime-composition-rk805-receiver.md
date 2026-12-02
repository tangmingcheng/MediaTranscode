# RK805 四源 C 合屏 H.264/HEVC RTP 至 H.264 3840×2160p30、AAC 双声道 TS/RTP 接收记录

接收端 192.168.96.122，UDP 42866 及 RC TCP 42868 均归属 VLC PID 14420，接收网卡 dumpcap PID 34672。两轮结束后核查进程身份，分别以 RC stop、quit 及抓包控制台 Ctrl+C 完成落盘。

~~~text
D:/Wireshark/dumpcap.exe -i \Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086} -s 0 -f "udp and dst host 192.168.96.122 and dst port 42866" -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk805-recv.pcapng -a duration:900
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk805-vlc.log --extraintf=rc --rc-host=127.0.0.1:42868 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk805-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk805-received.ts}}" --sout-keep rtp://@:42866' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
D:/VideoLAN/VLC/vlc.exe --no-one-instance -I dummy --ignore-config --no-media-library --vout=dummy --avcodec-hw=none --no-audio --video-filter=scene --scene-format=png --scene-ratio=1 --scene-width=480 --scene-replace --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk805-verify-S --start-time=S --stop-time=E --play-and-exit file:///D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk805-received.ts
~~~

离线原生快照 S/E 为 20/23、126/129、170/173、273/276 秒。20、170 秒四格亮度标准差分别为 [14.5,14.5,14.5,14.5]、[15.8,15.8,14.2,13.6]。126、273 秒的快照全屏亮度为 0。

## 线上 TS 和接收录像

网卡捕获 244726 个完整 RTP 包（PT 33、SSRC 684624910），全部序号连续，捕获丢弃 0。按到达顺序提取 RTP 负载并核验 TS 同步字后得 297488192 字节，SHA-256 为 c327fa33b389b6094c0ad1534a318d628c79572e1e362b05d203549cbdcc5303。VLC 录像 296446296 字节。分别严格解码两份 TS 的音视频，四次均退出 0。录像解码至 null 报告非单调 DTS。实时 VLC 有一次迟显 46 ms。

|数据|视频帧|AAC 包|排序后视频 PTS 间隔最小/中位/最大|排序后音频 PTS 间隔最小/中位/最大|
|---|---:|---:|---|---|
|网卡 TS|8470|12159|3000/3000/3000|2089/2090/2090|
|VLC 录像|8464|12151|959/3000/4072|690/2090/3161|

PTS 间隔单位为 90 kHz 刻度。网卡 H.264 视频 3840×2160、282.333333 秒，AAC 44100 Hz、双声道、282.331422 秒。

## 双轮恢复和画面运动

两份 TS 逐帧对照的命令与阈值沿用 [RK803](realtime-composition-rk803-receiver.md)，替换文件标识为 rk805。第一次持续纯黑区间 [3600,4167)；第二次从帧 7850 开始，网卡至第 8470 帧，VLC 至第 8464 帧。重入后各格正常内容与原片的匹配偏移（原片帧减去第二轮相对帧）依次为 +30、+30、−38、−83。连续至少 6 帧间隔低运动的有效匹配区间中，对应原片平均亮度变化最高 0.236/255，两轮均未检出明显额外冻结。第二轮 3 个边界段超出可匹配的原片帧范围。微顿及未匹配区段不由此判定。

网卡 AAC 静音仅在 120.003946–141.154104、260.154036–282.331429 秒，VLC 录像对应 119.927120–141.077347、260.077075–282.068322 秒。首次失源后静音，重入恢复有声；末次失源后静音持续至末尾。
