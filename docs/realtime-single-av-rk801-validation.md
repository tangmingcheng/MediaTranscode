# RK801 单源 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 的结束行为

源 PID 19200 自然退出 0，CLI 2028547 自行退出 1，监控 2028548、目标机 tcpdump 2024544、Windows VLC 33832、dumpcap 37764。CLI 启动后进入 running。进程平均整机 CPU 11.266677%，峰值工作集 38764544 B，droppedBuffers=0。

目标机 eth0 捕获 50 个 RTCP UDP 报文，内核丢包 0。视频 61021 与音频 61023 各有 25 个 SR 和 1 个 BYE。BYE 中的视频 SSRC 1782312712、音频 SSRC 732051546 都与同端口之前的 SR 一致，两次离开相隔 1.337 ms。CLI 在 12:55:33.640 和 .641 两次记录 rtp_source_unavailable reason=1（SenderLeft），时钟组从 generation=1 locked=1 变成 generation=2 invalidated_generation=1 locked=0。没有观察到 prepared_rtp_source_closing。随后 CLI 报 realtime runtime made no progress before timeout，AAC 关闭时仍有两帧排队。故障边界为已处理匹配的离开事件之后，到编码排空及 DAG 完成之前。RFC 3550 §6.6 定义的是指定 SSRC 的离开，单源会话的排空须依据计划中的全部成员及已接收媒体；合屏的独立输入离开则仍需允许恢复。[RFC 3550](https://www.rfc-editor.org/rfc/rfc3550.html#section-6.6)

恢复音频 builder 后字节核对一致，增量重建退出 0。复用 RK800 临时原生 AAC 容量条件和源文件。实际 CLI 和源命令如下，控制 FIFO 与监控同 RK800。[接收端记录](realtime-single-av-rk801-receiver.md)

~~~bash
/usr/sbin/tcpdump -i eth0 -n -s 0 -w control.pcap 'udp dst port 61021 or udp dst port 61023'
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id single-rk801 --input-type rtp --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp 'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210' --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42868 --sdp output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 <control >cli.log 2>cli-error.log & cli=$!
~~~
~~~powershell
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk801-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk801-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
~~~

目标机离线执行 python3 rtcp.py，以复合 RTCP 报文的长度字段遍历所有子包。

~~~python
import struct
from collections import Counter, defaultdict
counts=Counter()
reports=defaultdict(list)
leaving=[]
with open('control.pcap','rb') as f:
    h=f.read(24)
    assert h[:4]==bytes.fromhex('d4c3b2a1') and struct.unpack_from('<I',h,20)[0]==1
    while record:=f.read(16):
        sec,us,size,original=struct.unpack('<4I',record)
        d=f.read(size)
        assert len(d)==original==size and d[12:14]==bytes.fromhex('0800')
        u=14+4*(d[14]&15)
        port,length=struct.unpack_from('!HH',d,u+2)
        r=d[u+8:u+length]
        while r:
            assert len(r)>=4 and r[0]>>6==2
            n=4*(int.from_bytes(r[2:4],'big')+1)
            assert 4<=n<=len(r)
            kind=r[1]
            counts[port,kind]+=1
            if kind==200:
                reports[port].append(int.from_bytes(r[4:8],'big'))
            if kind==203:
                for i in range(r[0]&31):
                    ssrc=int.from_bytes(r[4+4*i:8+4*i],'big')
                    leaving.append((sec,us,port,ssrc,ssrc in reports[port]))
            r=r[n:]
print('counts',sorted(counts.items()),'bye',leaving)

~~~
