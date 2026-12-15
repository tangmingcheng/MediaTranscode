# 视频过期后主动刷新与发送损失

2026-12-15 在 .229 复用 /home/tang/mt-camera-309132b9/build，源码 309132b9 与发布版 8b49513c 仅文档不同。依赖 /home/tang/ffmpeg-rkmpp-bfe755c0，mtenv GCC 12.4。初次链接未成功，显式启用该前缀的运行库后成功。为分离主动刷新影响，按 Ninja 原编译参数从标准输入重新编译 MediaScheduledDatagramSenderNode.cpp，两份对象均在丢弃未提交数据报和发起请求处记录 CLOCK_REALTIME 和媒体边界。off 仅省略发送器向编码组的原子置位，保留状态转换及计数。on 保留原行为。两个对象分别在核心库之前链接，其余对象相同。未改生产源码、发布包、队列、时限或已有 fanout 刷新。

.232 摄像机 34020000001320000071_34020000001320000071 H264 720p25，通过 startSendRtp 发往 .229:61888（原始 RTP PT96，90 kHz）。供源 120 秒 stopSendRtp 后由调用方 SIGINT。每包按奇偶交替投递给两个 CLI，不改 RTP。SHA256 依次包含 UDP 长度及完整 RTP。原生快照与抓包用于观测，纯视频无音频漂移项。33、34 轮依次 H264、HEVC，0 号 off，1 号 on。39、40 轮交换开关。1 号端口均加 10，媒体标识 ab8-轮次-0-序号。VLC 快照前缀同媒体标识并追加短横线。

~~~text
/home/tang/mt-camera-309132b9/build/refresh-off/media_transcode_realtime_video_cli --media-id ab8-33-0-0 --input-type rtp --video-rtp-url rtp://192.168.130.229:61982 --video-rtp-codec h264 --video-rtp-payload-type 96 --video-rtp-clock-rate 90000 --open-timeout-ms 60000 --read-timeout-ms 2000 --analyze-duration-us 5000000 --probe-size 5000000 --video-codec h264 --width 1280 --height 720 --fps 30 --rc cbr --bitrate 6000 --gop 60 --no-audio --output-layout mpegts --output-transport rtp --rtp-host 192.168.96.122 --rtp-port 42992 --egress-capacity-bps 50000000 --sdp /tmp/mt-refresh-8b49513c/ab8-33-0-0/out.sdp
D:/VideoLAN/VLC/vlc.exe --intf=qt --no-one-instance --extraintf=rc --rc-quiet --rc-host=127.0.0.1:63382 --snapshot-format=png --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=ab8-33-0-0- rtp://@192.168.96.122:42992
tcpdump -ni any -s 0 -B 12288 -w wire udp dst port 42992 or udp dst port 61982
/usr/bin/ffprobe -v error -threads 2 -select_streams v:0 -count_frames -show_entries stream=codec_name,width,height,nb_read_frames -of csv=p=0 video.ts
~~~

临时控制器在板端内存运行，n 为轮次。每次核实身份后同时暂停两个进程。此为强制制造截止超期，不能代表无线自然背压。逐次记录从暂停开始至恢复后 2 秒的过期数、其中 IDR 边界数、相对恢复的首次请求时刻 ms、请求后过期数、最后一次过期相对时刻 ms。窗口外单列。off 请求时刻只是本应触发的时间。计数基于发送器末条汇总，接收器的同名字段不参与。

~~~python
import os,signal,time,pathlib,re
ps=[]
for i in (0,1):
 d=pathlib.Path('ab8-%d-0-%d'%(n,i))
 pid=int(re.search(r'log (\d+)',(d/'monitor').read_text()).group(1))
 ps.append((pid,d.name))
def check():
 for p,id in ps:
  a=open('/proc/%d/cmdline'%p,'rb').read().split(b'\0')
  assert id.encode() in a and a[0].endswith(b'media_transcode_realtime_video_cli')
print(ps)
start=time.monotonic()
for off in (11,21.65,32.3,43,53.65,64.3,75,85.65,96.3):
 time.sleep(max(0,start+off-time.monotonic()))
 check();paused=[]
 try:
  for p,id in ps:os.kill(p,signal.SIGSTOP);paused.append(p)
  t=time.time();time.sleep(.155)
 finally:
  for p in paused:os.kill(p,signal.SIGCONT)
 print(t,time.time())
~~~

### ab8-33-0-0 off eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.899,"rss":[2707456,30199808,30199808],"would_block":0,"expired_unsubmitted_datagrams":192,"submitted_after_deadline":0,"video_loss_recovery_requests":6,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[[13,42],[42,14],[25,43],[45,26],[27,46],[47,28],[29,48],[49,30],[31,50],[51,32],[33,52],[53,34],[35,54],[55,36],[37,56],[57,38]],"inputGap":9,"packets":73984,"maxRtp":1328,"miss":192,"bad":0,"cc":7,"span":120.061,"gap":397.38,"probePid":1765521,"probe":["h264,1280,720,3491"],"probeExit":0,"decode":7,"pid":"1757144 cap 1757146 log 1757148","window":119.62,"shared":43587,"total":43587,"holes":192,"frames":3480,"worst":397.4,"p99":95.8,"kbps":6058,"vlc":"32932","pics":["D56D6EF2DC","406BDDBFFA","535749FFB5"],"duration":"120.102"}
~~~

### ab8-33-0-1 on eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.953,"rss":[1028096,29728768,29728768],"would_block":0,"expired_unsubmitted_datagrams":157,"submitted_after_deadline":2,"video_loss_recovery_requests":6,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[[13,42],[42,14],[25,43],[45,26],[27,46],[47,28],[29,48],[49,30],[31,50],[51,32],[33,52],[53,34],[35,54],[55,36],[37,56],[57,38]],"inputGap":9,"packets":73639,"maxRtp":1328,"miss":157,"bad":0,"cc":7,"span":119.998,"gap":403.42,"probePid":1765531,"probe":["h264,1280,720,3488"],"probeExit":0,"decode":7,"pid":"1757290 cap 1757311 log 1757392","window":119.62,"shared":43587,"total":43587,"holes":157,"frames":3479,"worst":403.4,"p99":99.4,"kbps":6028,"vlc":"10472","pics":["2D2B996652","56BD2C6CC5","5D23A3274C"],"duration":"120.102"}
~~~
