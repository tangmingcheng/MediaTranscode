# RK804 原始 SDK 示例四源 RTP 至 H.264 1280×720p30、AAC 双声道 TS/RTP 接收记录

T-ROG 以太网 192.168.96.122，VLC PID 9344，dumpcap PID 36716。开流前核实 UDP 42862、RC TCP 42864 均属该 VLC。两轮结束后重新核查进程与端口归属，通过 RC stop、quit 关闭播放器，向 dumpcap 控制台发送 Ctrl+C。独立测得 1280×720p30，本轮覆盖此输出规格。

~~~text
D:/Wireshark/dumpcap.exe -i \Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086} -s 0 -f "udp and dst host 192.168.96.122 and dst port 42862" -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk804-recv.pcapng -a duration:900
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk804-vlc.log --extraintf=rc --rc-host=127.0.0.1:42864 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk804-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk804-received.ts}}" --sout-keep rtp://@:42862' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
D:/VideoLAN/VLC/vlc.exe --no-one-instance -I dummy --ignore-config --no-media-library --vout=dummy --avcodec-hw=none --no-audio --video-filter=scene --scene-format=png --scene-ratio=1 --scene-width=480 --scene-replace --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk804-verify-S --start-time=S --stop-time=E --play-and-exit file:///D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk804-received.ts
~~~

VLC 离线原生快照 S/E 为 20/22、126/128、269/271 秒。170/172 窗未生成文件，重试 168/173 秒并将 scene-ratio 改为 2，图像成功生成。首轮与重入快照四格的亮度标准差分别为 [23.8,24.8,13.6,24.8]、[23.9,32.7,19.8,31.3]。126、269 秒图像全帧纯黑。

## 接收完整性和时序

接收 244813 个 RTP 包（PT 33、SSRC 684624910），序号连续，捕获丢弃 0。按 RTP 负载顺序重组并核验 TS 同步字，297868140 字节，SHA-256 为 0d870ffdab590b26554b39a8842bc17a6e772b00cf33c98b7f37be0270ef2f94。VLC 录像为 296863468 字节。网卡 TS 的 H.264、AAC 严格解码各退出 0；录像亦均为 0。VLC 录像导出到 null 时报告非单调 DTS。播放器实时迟显一次，46 ms。

|数据|视频帧|AAC 包|视频 PTS 间隔最小/中位/最大|音频 PTS 间隔最小/中位/最大|
|---|---:|---:|---|---|
|网卡 TS|8329|11957|3000/3000/3000|2089/2090/2090|
|VLC 录像|8322|11947|778/3000/4276|509/2090/3365|

PTS 间隔单位为 90 kHz 刻度。网卡视频 277.633333 秒，AAC 44100 Hz 双声道、277.640989 秒。

## 四格运动和失源

使用 [RK803 的解码及观测命令](realtime-composition-rk803-receiver.md)，文件标识替换为 rk804。将同一原片缩至 64×36 灰度，对照网卡 TS 和录像每格的相邻帧变化。网卡全黑区间 [3597,4054)、[7669,8329)，录像尾黑场止于第 8322 帧。对两轮有内容且连续至少 6 个帧间隔处于低运动的区段对回原片，已匹配区段中的原片平均亮度变化最高 0.236/255，未检出明确额外冻结。第二轮有 3 个边界区段无法在源文件范围内完整匹配。低于约 200 ms 的短顿不在此判定范围。

网卡 AAC 静音段为 119.002585–135.116825、254.108685–277.640998 秒；VLC 录像对应 118.928299–135.042109、254.033900–277.333946 秒。首次全失源后静音，重入恢复有声；第二次失源后静音持续至接收结束。
