# RK807 新解包 C 示例四源 H.264/HEVC RTP 至 H.264 1280×720p30、AAC 双声道 TS/RTP 接收记录

接收机 192.168.96.122，VLC PID 23388，dumpcap PID 16680，启动后核实 RTP 42874、RC 42876 归属。双轮结束后经 RC stop、quit 及抓包进程 Ctrl+C 完成落盘。

~~~text
D:/Wireshark/dumpcap.exe -i \Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086} -s 0 -f "udp and dst host 192.168.96.122 and dst port 42874" -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk807-recv.pcapng -a duration:900
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk807-vlc.log --extraintf=rc --rc-host=127.0.0.1:42876 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk807-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk807-received.ts}}" --sout-keep rtp://@:42874' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
D:/VideoLAN/VLC/vlc.exe --no-one-instance -I dummy --ignore-config --no-media-library --vout=dummy --avcodec-hw=none --no-audio --video-filter=scene --scene-format=png --scene-ratio=1 --scene-width=480 --scene-replace --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk807-verify-S --start-time=S --stop-time=E --play-and-exit file:///D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk807-received.ts
~~~

离线 VLC 原生快照 S/E 为 20/23、122/125、130/133、170/173、265/268 秒。首轮、第二轮四格均非黑；122、265 秒全屏纯黑。130 秒快照为分批重入阶段，四格亮度标准差 [13.7,13.6,0.2,19.9]，左下格仍近黑。实时 VLC 一次迟显 43 ms。

## 接收与严格解码

捕获 255103 个完整 RTP 包（PT33，SSRC 684624910），跨回绕序号逐包连续，dumpcap 丢弃 0。提取负载、核验每 188 字节 TS 同步字后得到 312620500 字节，SHA-256 为 6bdb5a01b8a8d9eaa1da576ae96110cecf7641c5be9afc281f1e318e442dc71a。VLC 录像 311632372 字节。线端 H.264 1280×720、269.933333 秒；AAC 44100 Hz 双声道、269.955189 秒。两份文件的音频及视频严格解码均返回 0。录像输出到 null 时曾报非单调 DTS。

|数据|视频帧|音频包|排序后视频 PTS 最小/中位/最大间隔|排序后音频 PTS 最小/中位/最大间隔|
|---|---:|---:|---|---|
|网卡 TS|8098|11626|3000/3000/3000|2089/2090/2090|
|VLC 录像|8090|11614|868/3000/3422|599/2090/2512|

间隔单位为 90 kHz 时钟刻度。解码、TS 包检查与逐格对照方法沿用 [RK803](realtime-composition-rk803-receiver.md)，文件前缀替换为 rk807，解码使用 2 个线程和单滤镜线程。

## 卡顿与失源恢复

网卡线端和 VLC 录像全屏黑场均在 [3631,3825) 与 [7880,各自末尾)。以四格各自首次可见帧为基准校准原片。首轮匹配偏移均为 0。第二轮从第 3825 帧计，四格首次有内容帧为 0、0、442、81，原片相对轮内帧的偏移分别为 +31、+30、−412、−21。两份文件结果相同。能完整对齐的持续至少 6 个帧间隔的低运动段，对应原片的平均相邻亮度差最高 0.228/255。未检出明确额外冻结；首轮 1 段、第二轮 3 段超出源文件边界，较短微顿亦未由此排除。

网卡 AAC 静音段为 119.998095–142.245306 和 261.231497–269.955193 秒，VLC 对应 119.923197–142.170272 和 261.155986–269.600952 秒。首次失源后静音，选定源重入后恢复有声；第二次失源后静音持续至结束。
