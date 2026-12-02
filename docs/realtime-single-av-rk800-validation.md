# RK800 单源 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 画面分段核验

七文件 TS 修复 58412733，沿用 RK798 相同临时 AAC 对照，源 17880、CLI 1982263、监控 1982264、VLC 37472、tcpdump 1980749。源自然退出 0，CLI 自行退出 1，仍报 realtime runtime made no progress before timeout。进程平均整机 CPU 11.036343%，峰值工作集 39022592 B，droppedBuffers=0。本轮未制造失源重入。

目标机已恢复诊断前 builder，逐字节核对，恢复构建退出 0。两机原片 SHA-256 一致，输入为 1280×720、30/1、3600 帧。eth0 双向抓包共 223365 个报文、内核丢包 0。视频输入 106671 个 RTP 包，到达顺序出现跳变，按扩展序号排序后首末之间缺号 0；输出 116694 个 RTP 包，序号连续。取解码帧 1650–1949，各缩为 64×36 灰度，入口重组流与原片全部 300 帧逐字节相同。出口 TS 的最佳偏移为 0；60.233–60.567 秒的低运动段对应原片平均帧差仅 0.183/255。RK799 的两段异常持帧本轮未复现。不同轮次的抓包不能回溯归因。[VLC 接收记录](realtime-single-av-rk800-receiver.md)

实际运行在 RK800 项目临时目录，以 mkfifo control 和 exec 9<>control 启动 CLI，环境、计数诊断及原文件恢复办法同 RK798。Windows 源命令同 RK799，仅将文件标识改为 rk800。目标机抓包及离线分析如下。分析脚本不进入生产代码。

~~~bash
/usr/sbin/tcpdump -i eth0 -n -s 0 -w wire.pcap 'udp dst port 61020 or udp dst port 42868'
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id single-rk800 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42868 --sdp output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 <control >cli.log 2>cli-error.log & cli=$!
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk800-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk800-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
for name in reference input output; do case "$name" in reference) f=/home/tang/test-continuous-120s.mp4;; input) f=wire-in.h264;; output) f=wire-out.ts;; esac; /home/tang/ffmpeg-ab1e61a/bin/ffmpeg -hide_banner -loglevel error -threads 4 -i "$f" -map 0:v:0 -an -vf "trim=start_frame=1650:end_frame=1950,scale=64:36,format=gray" -frames:v 300 -fps_mode passthrough -f rawvideo "$name.gray" 2>"$name-decode.log" || break; done; python3 motion.py >motion.log; cat motion.log

~~~

离线 wire.py、生成排序版本的命令及 motion.py 如下，依次执行 python3 wire.py、生成 wire-sorted.py、python3 wire-sorted.py，然后解码并运行 motion.py。

~~~python
import struct
from pathlib import Path
last = {}
gaps = {}
counts = {}
prefix = bytes.fromhex('00000001')
with open('wire.pcap','rb') as p, open('wire-in.h264','wb') as video, open('wire-out.ts','wb') as ts:
    header = p.read(24)
    assert header[:4] == bytes.fromhex('d4c3b2a1') and struct.unpack_from('<I',header,20)[0] == 1
    while record := p.read(16):
        sec, us, size, original = struct.unpack('<4I',record)
        data = p.read(size)
        assert len(data) == size == original and data[12:14] == bytes.fromhex('0800')
        udp = 14+(data[14]&15)*4
        port,length = struct.unpack_from('!HH',data,udp+2)
        r = data[udp+8:udp+length]
        assert r[0] >> 6 == 2 and not r[0]&48 and not r[0]&15
        seq = int.from_bytes(r[2:4],'big')
        if port in last and (last[port]+1)&65535 != seq:
            gaps.setdefault(port,[]).append((sec,us,last[port],seq))
        last[port]=seq
        counts[port]=counts.get(port,0)+1
        b=r[12:]
        if port==42868:
            assert len(b)%188==0 and b[0]==0x47
            ts.write(b)
            continue
        assert port==61020
        typ=b[0]&31
        if typ==28:
            if b[1]&128:
                video.write(prefix+bytes([(b[0]&224)|(b[1]&31)]))
            video.write(b[2:])
        elif typ==24:
            start=1
            while start<len(b):
                n=int.from_bytes(b[start:start+2],'big')
                assert n and start+2+n<=len(b)
                video.write(prefix+b[start+2:start+2+n])
                start+=2+n
        else:
            assert 1<=typ<=23
            video.write(prefix+b)
print('packet_counts',counts,'sequence_discontinuities',{k:len(v) for k,v in gaps.items()},'first_events',{k:v[:8] for k,v in gaps.items()})

~~~
~~~python
from pathlib import Path
s=Path('wire.py').read_text()
a=s.index('        typ=b[0]&31')
z=s.index("print('packet_counts'")
block=s[a:z]
s=s[:a]+'''        expected=highest+1 if received else seq
        extended=expected+((seq-expected+32768)%65536-32768)
        if extended in received:
            assert received[extended][1]==b
        received[extended]=(int.from_bytes(r[4:8],'big'),b)
        highest=max(highest,extended)
    ids=sorted(received)
    holes=[(i,j,received[j][0]) for i,j in zip(ids,ids[1:]) if j!=i+1]
    print('input_missing',sum(j-i-1 for i,j,t in holes),'hole_positions_s',[(round(((t-received[ids[0]][0])%4294967296)/90000,3), j-i-1) for i,j,t in holes])
    for seq in ids:
        _,b=received[seq]
'''+block+s[z:]
s=s.replace('last = {}','received={}\nhighest=-1\nlast = {}')
Path('wire-sorted.py').write_text(s)

~~~
~~~python
from pathlib import Path
def frames(path):
    data=Path(path).read_bytes()
    assert len(data)%2304==0
    return [data[i:i+2304] for i in range(0,len(data),2304)]
def mad(a,b,stride=1):
    return sum(abs(x-y) for x,y in zip(a[::stride],b[::stride]))/len(a[::stride])
ref=frames('reference.gray')
out=frames('output.gray')
inp=frames('input.gray')
print('frames',len(ref),len(inp),len(out),'input_exact',ref==inp)
def match(offset):
    return sum(mad(out[i],ref[i+offset],8) for i in range(45,220,5))/35
shift=min(range(-40,41),key=match)
print('best_offset',shift,'anchor_MAD',round(match(shift),3))
start=0
for i in range(1,len(out)+1):
    if i<len(out) and mad(out[i],out[i-1])<0.255:
        continue
    if i-1-start>=6 and 0<=start+shift and i+shift<=len(ref):
        diffs=[mad(ref[j+shift],ref[j+shift-1]) for j in range(start+1,i)]
        print('low_motion_seconds',round(55+start/30,3),round(55+(i-1)/30,3),'source_mean_max',round(sum(diffs)/len(diffs),3),round(max(diffs),3))
    start=i

~~~

VLC 录像约 118.9 秒的 AAC 严格解码失败。同次 eth0 捕获的 wire-out.ts 在目标机与 Windows 均运行 ffmpeg -v error -xerror -i wire-out.ts -vn -af anull -f null -，两次均退出 0，Windows 使用与录像分析相同的 D:/mabs/local64/bin-video/ffmpeg.exe。错误只在接收录像检出，网络传输、VLC 接收或重封装各环节尚未区分。
