# RK745 发送端 TS 与 VLC 重封装的启动 DTS 对照

目标机及 Windows 媒体命令沿用 RK738，标识改为 rk745。run.sh 在启动源之前增加 tcpdump -p -i eth0 -s 0 -c 12000 -w wire.pcap 'udp and dst host 192.168.96.122 and dst port 42024'。源 PID 467617/467618、33716/24396，CLI 467619、监控 467621/467622、抓包 467615、VLC 31136。CLI 约 10 秒退出 1，首错 Datagram GBRA reservation misses its immutable completion deadline，sequence=6183 not_before_ns=10035561760 not_after_ns=10035409495，相差 152265 ns。平均 CPU 单核口径 172.13%，峰值工作集 63459328 B，droppedBuffers=0。VLC 录制 7148324 B，三张原生帧图。进程在执行全源失联步骤前结束，无法评估黑屏静音、持续漂移。

目标机出口共捕获 6181 个 PT 33 报文，所获 RTP 序号连续、所有 TS 同步字节正确、内核报丢包 0。发送端恢复的 TS 逐轨检查：视频 181 包，DTS 0–6.000000 秒；音频 259 包，0–5.990744 秒；两轨相邻 DTS 均严格递增。VLC 录制则有音频第 47 包 1.468111→1.415000 秒、视频第 30 包 1.366656→1.323678 秒（零基），与 RK744 同一位置。按 FFprobe 包数据 SHA256，VLC 回退音频包 b878b23da653… 在发送端音轨 DTS 为 1.091333 秒，视频包无直接哈希命中。结论限于本轮启动区间：发送端没有同类回退，回退出现在发送端抓包之后和 VLC 转封装录制之间。该对照无法进一步区分接收时钟处理与 VLC muxer。

分析命令：在两端分别运行 ffprobe -v error -show_packets -show_data_hash SHA256 -show_entries packet=stream_index,dts_time,data_hash -of json，对原始 TS 与录制 TS 各自按 stream_index 比较相邻 DTS。以下为目标机临时剥离 RTP 及分析脚本。

```python
import struct
f=open('wire.pcap','rb');h=f.read(24);assert h[:4]==b'\xd4\xc3\xb2\xa1'
out=open('wire.ts','wb');prev=None;n=gaps=0
while hdr:=f.read(16):
 size=struct.unpack('<4I',hdr)[2];pkt=f.read(size);assert len(pkt)==size
 assert pkt[12:14]==b'\x08\x00'
 u=14+(pkt[14]&15)*4;r=pkt[u+8:u+int.from_bytes(pkt[u+4:u+6],'big')]
 assert r[0]==128 and r[1]&127==33
 seq=int.from_bytes(r[2:4],'big');gaps+=int(prev!=None and seq!=(prev+1)%65536);prev=seq
 ts=r[12:];assert len(ts)%188==0 and all(ts[i]==71 for i in range(0,len(ts),188))
 out.write(ts);n+=1
print('packets',n,'gaps',gaps);out.close()
```

```python
import json,sys
p=json.load(open(sys.argv[1]))['packets']
for i in sorted(set(x['stream_index'] for x in p)):
 t=[x for x in p if x['stream_index']==i and 'dts_time' in x];print(i,len(t),t[0]['dts_time'],t[-1]['dts_time'],[(j,t[j-1]['dts_time'],t[j]['dts_time'],t[j]['data_hash']) for j in range(1,len(t)) if float(t[j]['dts_time'])<=float(t[j-1]['dts_time'])][:7])
```
