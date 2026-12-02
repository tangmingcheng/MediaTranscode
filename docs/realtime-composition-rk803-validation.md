# RK803 四源 RTP 至 H.264 3840×2160p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 双端网卡对照

使用 RK802 的生产构建和原规格输入，未加入临时 AAC 预算。目标机抓包 2104213、CLI 2107302、监控 2107317。第一轮源 PID 分别为 2107291、2107297、16108、24200，第二轮为 2117801、2117802、36228、21680。Windows VLC 35700、dumpcap 37240。八个 FFmpeg 均自然退出 0。两轮共观察到八次源代释放，第二次全失源后仍有输出，核对进程身份后发送 SIGINT，结束原因为 caller_stop，CLI 退出 0。进程平均整机 CPU 18.752425%，峰值工作集 80257024 B，workerErrors、droppedBuffers、deadline_misses、rtp_reorder_gap 均为 0。滤波相位日志取值为 15873 和 22676 ns。

发送端捕获 250039 个单一 SSRC 1120587820 的 PT33 数据报，序号相邻连续；过滤器计数 250102，内核丢包 0。按捕获顺序提取 303333676 字节 TS，SHA-256 为 5c697fb696813308db5e16d91c994d75309336b2d27298d5cbfa54799d4927d8。Windows 收到全部 250102 个连续 RTP 包，重组 TS 为 303349844 B；前 303333676 B 与发送端哈希完全相同，接收端额外记录的 63 包共 16168 B。目标机对发送端已捕获内容进行严格音视频解码，退出 0。Windows 对完整网卡 TS 和 VLC 录像分别严格解码视频与音频，四次均退出 0。RK802 的损坏 I 帧未在本轮复现。[Windows 到达与 VLC 对照](realtime-composition-rk803-receiver.md)

同 RK802 在 acceptance/rk803 内创建 control FIFO。第二轮复用下列源命令，日志重命名为 re-s0、re-s1、rk803-re-source2、rk803-re-source3。

~~~bash
/usr/sbin/tcpdump -i eth0 -n -s 0 -w wire.pcap 'udp dst port 42860'
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >s0.out 2>s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >s1.out 2>s1.log & s1=$!
/home/tang/MediaTranscode-composition-09093919/out/build/rk-release/media_transcode_realtime_video_cli --media-id composition-rk803 --inputs '--input-type rtp --input-latency-ms 100 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61030 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 150 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://127.0.0.1:61040 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --inputs '--input-type rtp --input-latency-ms 200 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61020 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --audio-rtp-url rtp://192.168.130.229:61022 --audio-rtp-codec aac --audio-rtp-payload-type 97 --audio-rtp-clock-rate 44100 --audio-rtp-channels 2 --audio-rtp-fmtp '"'"'profile-level-id=1;mode=AAC-hbr;sizelength=13;indexlength=3;indexdeltalength=3;config=1210'"'"'' --inputs '--input-type rtp --input-latency-ms 250 --open-timeout-ms 30000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-rtp-url rtp://192.168.130.229:61050 --video-rtp-codec hevc --video-rtp-payload-type 96 --video-rtp-clock-rate 90000' --preparation-storage-limit-bytes 2147483648 --grid fixed --audio-source 2 --egress-capacity-bps 50000000 --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42860 --sdp output.sdp --video-codec h264 --rc vbr --min-bitrate 8000 --max-bitrate 12000 --width 3840 --height 2160 --fps 30 --bitrate 8000 --gop 60 --audio-codec aac --audio-rc cbr --audio-bitrate 192 --sample-rate 44100 --channels 2 <control >cli.log 2>cli-error.log & cli=$!
python3 wire.py
/home/tang/ffmpeg-ab1e61a/bin/ffmpeg -hide_banner -v error -xerror -threads 8 -i send.ts -map 0:v:0 -map 0:a:0 -f null -
~~~
~~~powershell
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61020?rtcpport=61021&pkt_size=1200&localaddr=192.168.96.122" -map 0:a:0 -vn -c:a copy -f rtp -payload_type 97 -rtpflags send_bye "rtp://192.168.130.229:61022?rtcpport=61023&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk803-source2.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk803-source2.log' -PassThru; Write-Output "SOURCE2_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE2_EXIT=$($p.ExitCode)"; exit $p.ExitCode
$p=Start-Process -FilePath 'D:/mabs/local64/bin-video/ffmpeg.exe' -ArgumentList '-hide_banner -nostdin -re -i D:/Code/MyCode/MediaTranscode/out/acceptance/test-continuous-120s.mp4 -map 0:v:0 -an -c:v hevc_nvenc -rc cbr -b:v 8000k -g 60 -f rtp -payload_type 96 -rtpflags send_bye "rtp://192.168.130.229:61050?rtcpport=61051&pkt_size=1200&localaddr=192.168.96.122"' -WindowStyle Hidden -RedirectStandardOutput 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk803-source3.out' -RedirectStandardError 'D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk803-source3.log' -PassThru; Write-Output "SOURCE3_PID=$($p.Id)"; $p.WaitForExit(); Write-Output "SOURCE3_EXIT=$($p.ExitCode)"; exit $p.ExitCode
~~~

发送端临时 wire.py 如下。

~~~python
import hashlib
import struct
h=hashlib.sha256()
count=size=gaps=0
prev=None
ssrc=None
with open('wire.pcap','rb') as f, open('send.ts','wb') as out:
    hdr=f.read(24)
    assert hdr[:4]==bytes.fromhex('d4c3b2a1') and struct.unpack_from('<I',hdr,20)[0]==1
    while rec:=f.read(16):
        _,_,cap,length=struct.unpack('<4I',rec)
        data=f.read(cap)
        assert len(data)==length==cap and data[12:14]==bytes.fromhex('0800')
        u=14+4*(data[14]&15)
        port,n=struct.unpack_from('!HH',data,u+2)
        assert port==42860
        r=data[u+8:u+n]
        assert r[0]==128 and (r[1]&127)==33
        seq=int.from_bytes(r[2:4],'big')
        member=int.from_bytes(r[8:12],'big')
        assert ssrc is None or member==ssrc
        ssrc=member
        if prev is not None and seq != (prev+1)%65536:
            gaps+=1
        prev=seq
        b=r[12:]
        assert len(b)%188==0 and all(b[i]==71 for i in range(0,len(b),188))
        h.update(b)
        out.write(b)
        count+=1
        size+=len(b)
print('ssrc',ssrc,'datagrams',count,'discontinuities',gaps,'bytes',size,'sha256',h.hexdigest())

~~~
