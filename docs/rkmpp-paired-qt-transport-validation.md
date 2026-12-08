# RKMPP 有线和 WLAN 普通 Qt 对照

两板顺序运行 e6cb39f0 的同一候选（SHA-256 `18c5b6b37b83bc55134b4bd7e06d6d2c9c6be6252b530ba67deef4abd4b032cb`）和便携依赖。120 秒 H.264 MP4 原片 SHA-256 为 `6e0de760672a6b8386b59b22f824de442e2a5ef7594d7b872c6851b64cabca9b`。输入 H.264 RTP，输出 MPEG-TS/RTP、HEVC 1920×1080、30 fps、CBR 6000 kbps、GOP 60。纯视频链路无 A/V 漂移指标。

## 实际命令

有线复测通过 SSH 在 .229 执行以下命令。首次构图诊断使用 `/tmp/mtpair229`、`source /opt/mt-tools/mtenv.sh; mtenv on; ffenv on` 及 `stdbuf -oL -eL /home/tang/mt232-sender-20261207/candidate-cli`，其余 CLI 与 FFmpeg 参数相同。

```bash
mkdir /tmp/mtpair229b && cd /tmp/mtpair229b && mkfifo control && exec 3<>control
tcpdump -ni lo -s 160 -w control.pcap 'udp dst port 61031 or udp dst port 61030' >inputcap.log 2>&1 & echo $! >inputcap.pid
tcpdump -ni eth0 -s 0 -w output.pcap 'udp dst port 42870' >outputcap.log 2>&1 & echo $! >outputcap.pid
env -u LD_LIBRARY_PATH -u LD_PRELOAD -u LD_AUDIT stdbuf -oL -eL /home/tang/mt232-paired-e6cb39f0/bin/media_transcode_realtime_video_cli --media-id mt232-sender --input-type rtp --video-rtp-url rtp://192.168.130.229:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42870 --sdp single.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 30 --bitrate 6000 --gop 60 --no-audio <control >cli.log 2>&1 & cli=$!; echo $cli >cli.pid
sleep 1; /usr/bin/ffmpeg -nostdin -hide_banner -loglevel error -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.130.229:61030?pkt_size=1200' >source.sdp 2>source.log & src=$!; echo $src >source.pid
(while kill -0 $cli 2>/dev/null; do date +%s.%N; ps -p $cli -o pid=,%cpu=,rss=,nlwp=; echo 'status 1' >&3; sleep 2; done) >metrics.log & mon=$!; echo $mon >monitor.pid
cat *.pid; wait $src; echo $? >source.status; wait $cli; echo $? >cli.status; kill -INT $(cat inputcap.pid) $(cat outputcap.pid); wait; tail -6 cli.log
```

无线轮在 .232 执行以下命令。标准原片预先上传至临时位置并核对哈希。

```bash
cd /tmp/mtpair232 && mkfifo control && exec 3<>control
python3 capture.py lo control.pcap 'udp dst port 61031 or udp dst port 61030' >inputcap.log 2>&1 & echo $! >inputcap.pid
python3 capture.py wlan0 output.pcap 'udp dst port 42870' >outputcap.log 2>&1 & echo $! >outputcap.pid
stdbuf -oL -eL /opt/media-transcode-realtime-candidate-e6cb39f0/bin/media_transcode_realtime_video_cli --media-id mt232-sender --input-type rtp --video-rtp-url rtp://192.168.110.232:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.110.204 --rtp-port 42870 --sdp single.sdp --video-codec hevc --rc cbr --width 1920 --height 1080 --fps 30 --bitrate 6000 --gop 60 --no-audio <control >cli.log 2>&1 & cli=$!; echo $cli >cli.pid
sleep 1; /usr/bin/ffmpeg -nostdin -hide_banner -loglevel error -re -i /tmp/mtpair232-source.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://192.168.110.232:61030?pkt_size=1200' >source.sdp 2>source.log & src=$!; echo $src >source.pid
(while kill -0 $cli 2>/dev/null; do date +%s.%N; ps -p $cli -o pid=,%cpu=,rss=,nlwp=; echo 'status 1' >&3; sleep 2; done) >metrics.log & mon=$!; echo $mon >monitor.pid
cat *.pid; wait $src; echo $? >source.status; wait $cli; echo $? >cli.status; kill -INT $(cat inputcap.pid) $(cat outputcap.pid); wait; tail -6 cli.log
```

.232 没有 tcpdump，以系统 libpcap 记录入站 RTP/RTCP 和 wlan0 出站 UDP，临时 capture.py 内容如下。

```python
import ctypes as C, ctypes.util, sys
p=C.CDLL(ctypes.util.find_library('pcap'))
def fn(name,result,*args):
    f=getattr(p,name)
    f.restype=result
    f.argtypes=args
    return f
ptr,sz,st,i=C.c_void_p,C.c_uint,C.c_char_p,C.c_int
buf=C.create_string_buffer(256)
h=fn('pcap_open_live',ptr,st,i,i,i,st)(sys.argv[1].encode(),65535,0,50,buf)
assert h,buf.value
class Bpf(C.Structure):
    _fields_=[('length',sz),('insns',ptr)]
b=Bpf()
assert fn('pcap_compile',i,ptr,ptr,st,i,sz)(h,C.byref(b),sys.argv[3].encode(),1,0xffffffff)==0
assert fn('pcap_setfilter',i,ptr,ptr)(h,C.byref(b))==0
dump=fn('pcap_dump_open',ptr,ptr,st)(h,sys.argv[2].encode())
assert dump
import signal
def stop(*_):
    fn('pcap_breakloop',None,ptr)(h)
signal.signal(signal.SIGINT,stop)
# Dispatch bounded batches so Python can service SIGINT.
on=True
def end(*_):
    global on
    on=False
signal.signal(signal.SIGINT,end)
import time
assert fn('pcap_setnonblock',i,ptr,i,st)(h,1,buf)==0
while on:
    time.sleep(.005)
    assert fn('pcap_dispatch',i,ptr,i,ptr,ptr)(h,128,p.pcap_dump,dump)>=0
fn('pcap_dump_close',None,ptr)(dump)
```

接收机命令如下。首轮失败诊断用以太网接口 6、pair229.pcapng。复测沿用同一普通 Qt 窗口，独立采包为 pair229b.pcapng。无线轮另开 VLC 更换前缀、日志与抓包接口。原生快照按下列 HTTP 命令逐次请求。

```powershell
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --no-qt-minimal-view --embedded-video --no-fullscreen --network-caching=1000 --extraintf=http --http-host=127.0.0.1 --http-port=63232 --http-password=mt232-local --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=pair229- --snapshot-format=png --file-logging --log-verbose=2 --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/pair229-vlc.log rtp://@:42870
D:/Wireshark/dumpcap.exe -i 6 -f "src host 192.168.130.229 and udp dst port 42870" -a duration:240 -w D:/Code/MyCode/MediaTranscode/out/acceptance/pair229b.pcapng -q
D:/VideoLAN/VLC/vlc.exe --no-one-instance --intf qt --no-qt-minimal-view --embedded-video --no-fullscreen --network-caching=1000 --extraintf=http --http-host=127.0.0.1 --http-port=63232 --http-password=mt232-local --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=pair232- --snapshot-format=png --file-logging --log-verbose=2 --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/pair232-vlc.log rtp://@:42870
D:/Wireshark/dumpcap.exe -i 5 -f "src host 192.168.110.232 and udp dst port 42870" -a duration:240 -w D:/Code/MyCode/MediaTranscode/out/acceptance/pair232.pcapng -q
Invoke-RestMethod -Uri 'http://127.0.0.1:63232/requests/status.json?command=snapshot' -Headers @{Authorization='Basic Om10MjMyLWxvY2Fs'} | Select-Object state,time
```

## .229 结果

首次诊断 CLI 937235 在构图时退出 1，错误为 `HardwareUnavailable: shared source copy requires a verified independent allocation and synchronous completion implementation`。该环境实际 FFmpeg 为 ab1e61a，便携库为 92aec19。源 937260 自然退出 0，监控 937261，板端采包 937233/937234，接收采包 38008，VLC 46332。CLI 唯一采样 CPU 3.0% 单核、RSS 13428 KiB。此轮无输出。

便携库复测 CLI/源/监控 PID 为 949972/950118/950119，板端采包 949964/949965，接收采包 50128。源自然退出 0。末个输入 RTP 的 SSRC 为 0xd3c4473f、序号 45026、时间戳 3834877373、marker=1。共 106671 个输入 RTP、3600 个 marker、0 序号缺口。40.862 ms 后 lo 捕获同 SSRC 的 RTCP BYE。板端输入及输出 tcpdump 均报告内核丢包 0。

有线两端均捕获 75986 个连续媒体 RTP，唯一 SSRC 为 0x333489c3，序号 8014→18463（含回绕）。接收时长 124.865 秒，最大相邻间隔 69.93 ms。sender 提交 76017 个数据报（含 31 个控制），WouldBlock、可写等待、过期未交、迟交均为 0。默认 Qt D3D11VA 获得 28 个表面，无图像分配失败、send_packet critical、PCR too late 或 buffer deadlock 日志。原生快照时间为接收机 13:20:52、13:21:24、13:21:46、13:22:17、13:22:42，哈希前缀 cfc8b904、1fa47315、9c9c6db8、0a1521f6、48386a91；最后一次在末包后。采样时刻有新画面。

编码包跨边推入/弹出均 14364。平均/峰值进程 CPU 占八核整机 5.35%/12.78%，工作集 27742208→32083968 B。上一已完成 AU 的 abort trace 为 canonical_sequence=3591。13:22:24.145 仍 running，13:22:24.146 failed，距 BYE 约 5.230 秒。CLI 退出 1，原始最终错误为 `NotInitialized: realtime runtime made no progress before timeout`，final workerErrors=1、errors=1、stalledIntervals=1；RawRtpInputNode 报 `Cancelled: RTP runtime receive was stopped`。未发现带 SenderLeft、EndGeneration、rtp_source_unavailable 的应用日志。线端 BYE 不能确认应用已转换知会事件或完成 decoder drain。

## 尾帧核对

.229 原片为 1280×720、30 fps、3600 帧，末 RTP 与首 RTP 的时间戳相差 119.9667 秒。以太网两端的 RTP 负载顺序拼接后 TS SHA-256 均为 `6c189dab0bc825ad8db6c63a258b93c03a731f0fa989c11dd6c5d02f49f341bb`。ffprobe 得到 3591 个 HEVC 视频包，首末 PTS 为 42490.066667、42609.733333 秒，末包 25889 字节。整流严格离线解码退出 0。

以显式软件解码器分别读取原片和有线输出；末 4 秒各得到 120 张 64×36 灰度图，逐张在对方窗口内计算像素平均绝对差。输出倒数第 20、10、3、2、1 帧的最小差均对应原片相同尾部位置。末帧对原片末帧为 0.628，对次选原片倒数第二帧为 0.852。开头画面相似，输出第 19 帧与原片第 28 帧差 0.635，次选为第 27 帧的 0.826。证据支持本轮有线输出送达原片尾部；总数净少 9 帧，缺失帧的精确集合未经逐帧证明。末段随机定位的 FFmpeg 打印过缺少参考帧 POC 50，整流严格解码与末帧比较分别记录。

```bash
ffmpeg -nostdin -v error -xerror -c:v hevc -i received.ts -map 0:v:0 -f null -
/usr/bin/ffmpeg -nostdin -v error -c:v h264 -sseof -4 -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -vf scale=64:36,format=gray -vsync 0 -y -f rawvideo tail-src.gray
/usr/bin/ffmpeg -nostdin -v error -c:v hevc -sseof -4 -i received.ts -map 0:v:0 -vf scale=64:36,format=gray -vsync 0 -y -f rawvideo tail-out.gray
```

## .232 结果

CLI/源/监控 PID 为 1736605/1736619/1736620；板端采包 1736603/1736604，接收采包 38568，VLC 12460。源自然退出 0，末 RTP 序号 43648、时间戳 4150099011、marker=1、SSRC 0x23cac361。共 106671 个输入 RTP、3600 个 marker、0 序号缺口。29.784 ms 后 lo 捕获同 SSRC 的 BYE。CLI 的 RTCP adapter 退出累计 24 个数据报，未打印 SenderLeft/EndGeneration 事件。13:25:29.337 仍 running，13:25:30.342 failed，距 BYE 5.089 秒，CLI 退出 1，最终错误同有线。workerErrors=1、errors=1、stalledIntervals=1，RawRtpInputNode 报取消。上一已完成 AU canonical_sequence=3440，编码包跨边推入/弹出均 13760。进程整机 CPU 平均 3.03%、峰值 5.67%，工作集 28532736→33693696 B。

wlan0 出站采得 56953 个媒体 RTP，含回绕，序号 8014→15437；Windows 收 56802 个，42 次相邻序号缺口，跨度 120.814 秒。八处超过 0.8 秒的接收间隔为 3.965–4.188 秒，涉及相邻 RTP 序号 16635→16636、25627→25628、33946→33947、43517→43518、52858→52859、62301→62302、6452→6453、15263→15264。按出现顺序在发端同包对的间隔分别为 0.271、0.292、0.276、0.402、29.873、28.532、27.511、68.671 ms。另有八次板端发包间隔 3.824–3.993 秒，均同时跳序号。sender 提交 56983 个数据报，WouldBlock/等待各 842，过期未交 16008，迟交 0。连续序号数据报的长接收延迟出现在板端采包钩子与接收抓包之间；另一些数据报在应用层已过期。有线和无线涉及两块不同硬件、系统内核和路径，现有证据不能把差值全部归到单个无线驱动。

同一 SSRC 的板端无线输出 TS 离线 ffprobe 读出 2695 个视频包，放宽错误处理可解 2695 帧，报缺少参考帧及非法 cu_qp_delta。整流严格解码退出 1，原始错误为 `received.ts: corrupt input packet in stream 0`。板端采包未记录 libpcap 丢包统计，数字以实际捕获为限。

无线 Qt 五次原生快照均不同，接收机时间 13:23:57、13:24:24、13:24:50、13:25:19、13:26:00；哈希前缀 261f54ce、55e90be9、ddc0d3ff、6a7cfdae、1df3bc29。末张在停流后。日志有 5 次 PCR 过晚、6 次 buffer deadlock、39 次画面过晚。第 4 张快照后报一次硬件图像分配失败，随即出现 avcodec_send_packet critical error。VLC 日志无逐条墙钟时间。该轮采样时刻画面有推进，未复现此前连续多张末段快照相同；采样间的短时冻结仍可能发生。有线、无线均未通过停源自然收尾，无线还未通过完整连续交付。

## 临时抓包分析

下列临时 Python 用于两块板读取 pcap 中的 RTP 首末包、序号缺口、marker、复合 RTCP BYE。后续按同一序号、出现次序比对 UDP 长间隔，并从发端 RTP 头后的 TS 提取媒体用于离线校验。

```python
import struct,sys,socket,zlib
def packets(path):
    with open(path,'rb') as f:
        h=f.read(24)
        e='<' if h[:4]==b'\xd4\xc3\xb2\xa1' else '>'
        link=struct.unpack(e+'I',h[20:24])[0]
        print('link',link)
        while True:
            h=f.read(16)
            if not h: break
            s,u,n,_=struct.unpack(e+'4I',h)
            d=f.read(n)
            off={1:14,113:16,276:20}[link]
            if len(d)<off+28 or d[off]>>4!=4:continue
            off+=(d[off]&15)*4
            port=struct.unpack_from('>H',d,off+2)[0]
            yield (s+u/1e6,port,d[off+8:])
for file in sys.argv[1:]:
    first=last=None; rows=0; gaps=[]; discontinuities=0; markers=0; ids=set()
    for t,port,r in packets(file):
        if port==61031:
            pos=0
            while len(r)-pos>=8:
                v,k,l,ss=struct.unpack_from('>BBHI',r,pos)
                if k==203: print('BYE',t,hex(ss))
                pos+=(l+1)*4
            continue
        if len(r)<12: continue
        v,k,seq,ts,ss=struct.unpack_from('>BBHII',r)
        row=(t,seq,ts,hex(ss),k>>7)
        if not first:first=row
        if last:
            if ((last[1]+1)&65535)!=seq:discontinuities+=1
            if t-last[0]>.8:gaps.append((round(t-last[0],4),last[1],seq))
        markers+=k>>7; ids.add(ss); last=row; rows+=1
    print(file,rows,first,last,markers,discontinuities,gaps,ids)
```

两板本轮进程和 Windows 接收进程均已退出。本轮板端临时目录、上传的原片副本、本机抓包、日志、快照及临时 known_hosts 已逐项清除并核对；标准复用源及便携候选保留。
