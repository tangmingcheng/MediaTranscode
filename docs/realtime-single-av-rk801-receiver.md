# RK801 单源 H.264/AAC RTP 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 接收对照

Windows 接收网卡上的 AAC 通过 FFmpeg 严格解码。VLC 接收并重封装的录像在音频访问单元内部截断，两者的全部共同字节一致。本次证据将录像尾部 AAC 报错定位于生成该接收录像的环节。CLI 的退出原因另见目标机记录。

## 接收与原生快照

UDP 42868 和 TCP 42870 启动前均空闲。以太网 IPv4 地址 192.168.96.122。dumpcap PID 37764，VLC PID 33832，核对 RTP/RC 两端口均属该 VLC。源与 CLI 退出后先向该播放器发送 RC stop、quit，再核对 dumpcap 命令行并向其控制台发送 Ctrl+C。抓包共 116735 个，接口报告丢弃 0。录像 143149216 字节。

~~~text
D:/Wireshark/dumpcap.exe -i \Device\NPF_{A0811EF8-0715-41D7-B26D-BA0B299F3086} -s 0 -f "udp and dst host 192.168.96.122 and dst port 42868" -w D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk801-recv.pcapng -a duration:600
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk801-vlc.log --extraintf=rc --rc-host=127.0.0.1:42870 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk801-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk801-received.ts}}" --sout-keep rtp://@:42868' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
D:/VideoLAN/VLC/vlc.exe --no-one-instance -I dummy --ignore-config --no-media-library --vout=dummy --avcodec-hw=none --no-audio --video-filter=scene --scene-format=png --scene-ratio=1 --scene-width=480 --scene-replace --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk801-verify --start-time=59 --stop-time=61 --play-and-exit file:///D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk801-received.ts
~~~

## 音频尾部

所有 RTP 数据报 PT 33、SSRC 676670026，按到达顺序检查，跨回绕的相邻序号均连续。按 IP/UDP 和 RTP CSRC、扩展头及 padding 长度取负载，逐包确认 TS 负载长度为 188 的整数倍、每个 TS 包以 0x47 开始。直接拼接出 143838800 字节原始 TS。

|对照项|网卡 RTP 负载拼接|VLC 重封装文件|
|---|---:|---:|
|AAC 包数|5137|5130|
|按解复用顺序拼接 AAC 数据|2923259 B|2918771 B|
|FFmpeg 严格 AAC 解码退出码|0|−1094995529|

VLC 文件的全部 2918771 个音频字节等于线上音频的同长前缀，少 4488 字节。前 5129 个完整包的 SHA-256 匹配，第 5130 个录像音频包仅剩 170 字节，解码报 decode_band_types: Input buffer exhausted before END element found。该结论不能进一步区分 VLC 接收缓冲、复用、关闭时刷新等内部步骤。

~~~text
ffmpeg -v error -xerror -i FILE -vn -af anull -f null -
ffprobe -v error -select_streams a:0 -show_packets -show_entries packet=pts,size,data_hash -show_data_hash sha256 -of json FILE
ffmpeg -v error -i FILE -map 0:a:0 -c copy -f data -
~~~

## 画面及时间戳

网络 TS 解出 3578 帧，按呈现顺序排序后相邻 PTS 均为 3000/90000 秒。VLC 文件解出 3573 帧，排序后的相邻 PTS 最小/中位/最大为 959/3000/3985 个 90 kHz 刻度。实时 VLC 报告一次迟显 46 ms。离线 VLC 原生快照 480×272，亮度范围 0–206。

分别将两份 TS 与 120 秒原片解码为 64×36 灰度，按 [RK800](realtime-single-av-rk800-receiver.md) 方法进行内容对照，局部校准范围 ±65 帧。两份 TS 各检出 30 段连续至少 6 个帧间隔的低运动段，对应原片平均帧差最大均为 0.203/255，均未检出额外冻结。输出帧 1790–1848 的窗口与原片相同帧对齐，偏移 0，原片时间为 59.667–61.600 秒。RK799 的第 60 秒异常未复现。该检查不覆盖未送达的源尾部或不足 6 帧间隔的短顿。
