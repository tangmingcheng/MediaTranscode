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

### 第 33 轮事件

暂停控制 1758894，供源 400392。以下先 0 后 1，分别列输入哈希、逐次过期和 IDR 时序。IDR 表每行依次为事件、视频 CC 跳变、下一连续 IDR 首末、编码器刷新日志和队列压力相对恢复的毫秒数。

~~~text
1758154 ready
forwarded 43587
43587 3397e22902ec10e112640f536b652bfc74741949d54e55195b7b3afe571b5ca7
43587 3397e22902ec10e112640f536b652bfc74741949d54e55195b7b3afe571b5ca7

categories 192 Counter({5: 97, 3: 68, 0: 26, 2: 1}) triggers 6
17 0 10.86 0 7.18
4 0 - - 7.44
42 41 76.12 0 4.88
17 0 - - 5.35
32 28 56.86 0 10.99
11 0 7.46 0 5.13
20 0 6.59 0 5.46
4 0 - - 7.39
45 0 11.21 0 10.35
outside 0
categories 157 Counter({5: 126, 0: 31}) triggers 6
20 0 18.67 0 16.39
4 0 - - 5.91
12 0 15.21 0 9.75
19 0 - - 2.43
25 0 12.79 0 10.13
12 0 3.91 0 2.43
16 0 4.76 0 2.99
4 0 - - 2.34
45 0 14.79 0 12.07
outside 0

1 [10.8] 1159.9 1231.8 [] []
2 [] 957.6 1041.9 [] []
3 [10.1] 1864.6 1942.8 [] []
4 [7.6] 7.6 96.5 [] []
5 [14.0] 1904.6 1992.8 [] []
6 [7.3] 1389.3 1484.0 [] []
7 [6.5] 753.5 839.9 [] []
8 [] 268.3 352.7 [] []
9 [11.2] 51.4 123.8 [] []
IDR 7 False [1221.0, 1932.8, 88.9, 1978.8, 1476.6, 833.3, 112.6]
1 [18.6] 228.9 324.8 [18.7] []
2 [] 220.1 286.2 [] []
3 [15.1] 230.8 328.6 [45.9] []
4 [6.1] 6.1 101.5 [] []
5 [12.8] 71.9 162.7 [21.1] []
6 [3.9] 123.2 213.7 [37.4] [39.4]
7 [4.7] 120.9 204.6 [42.1] []
8 [] 1637.2 1695.6 [] []
9 [14.8] 146.4 225.7 [29.8] []
IDR 7 False [306.2, 313.4, 95.4, 150.0, 209.8, 199.9, 210.9]
~~~

### ab8-34-0-0 off eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.703,"rss":[3432448,29851648,29851648],"would_block":0,"expired_unsubmitted_datagrams":126,"submitted_after_deadline":0,"video_loss_recovery_requests":7,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[[18,32],[34,19],[20,35],[35,21],[22,36],[37,23],[24,38],[39,25],[28,40],[41,29],[30,42],[43,31],[31,44]],"inputGap":7,"packets":73412,"maxRtp":1328,"miss":126,"bad":0,"cc":7,"span":119.999,"gap":700.06,"probePid":1775127,"probe":["hevc,1280,720,3315"],"probeExit":0,"decode":14,"pid":"1766558 cap 1766562 log 1766571","window":119.7,"shared":43620,"total":43620,"holes":126,"frames":3445,"worst":700.1,"p99":74.1,"kbps":6024,"vlc":"31616","pics":["A5D6890664","9BBABD07BD","8502F5C400"],"duration":"120.104"}
~~~

### ab8-34-0-1 on eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.768,"rss":[1191936,30236672,30236672],"would_block":0,"expired_unsubmitted_datagrams":238,"submitted_after_deadline":2,"video_loss_recovery_requests":8,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[[18,32],[34,19],[20,35],[35,21],[22,36],[37,23],[24,38],[39,25],[28,40],[41,29],[30,42],[43,31],[31,44]],"inputGap":7,"packets":72663,"maxRtp":1328,"miss":238,"bad":0,"cc":9,"span":120.039,"gap":700.01,"probePid":1775218,"probe":["hevc,1280,720,3453"],"probeExit":0,"decode":13,"pid":"1766606 cap 1766609 log 1766630","window":119.7,"shared":43620,"total":43620,"holes":238,"frames":3442,"worst":700,"p99":77.9,"kbps":5949,"vlc":"34432","pics":["E4179BBFA1","1E5F68A95D","BAEE30869E"],"duration":"120.104"}
~~~

### 第 34 轮事件

暂停控制 1768899，供源 416731。以下先 0 后 1，分别列输入哈希、逐次过期和 IDR 时序。IDR 表每行依次为事件、视频 CC 跳变、下一连续 IDR 首末、编码器刷新日志和队列压力相对恢复的毫秒数。

~~~text
1767286 ready
forwarded 43620
43620 a5420ef4cb8a278688406b2e32d7e0b657d2a3574abebec72986fc8f8616cc94
43620 a5420ef4cb8a278688406b2e32d7e0b657d2a3574abebec72986fc8f8616cc94

categories 126 Counter({5: 76, 0: 37, 3: 13}) triggers 7
15 0 36.07 0 3.37
4 0 - - 5.48
12 0 10.47 0 7.14
19 13 35.97 0 13.58
20 0 12.73 0 8.11
13 0 76.8 0 75.01
20 0 6.66 0 4.33
19 0 5.85 0 3.93
4 0 - - 2.93
outside 0
categories 238 Counter({3: 110, 5: 99, 0: 27, 2: 1, 1: 1}) triggers 8
33 0 39.64 0 5.26
22 0 39.68 0 10.04
12 0 - - 7.99
11 0 9.59 0 6.62
45 41 56.56 0 7.35
76 71 89.18 0 88.61
20 0 5.85 0 4.86
14 0 9.17 0 5.77
5 0 0.99 0 -1.55
outside 0

1 [35.9] 136.0 194.8 [] []
2 [] 1967.1 2038.8 [] []
3 [10.4] 2390.5 2452.5 [] []
4 [14.2] 1805.3 1874.0 [] []
5 [12.7] 1568.7 1632.0 [] []
6 [76.8] 1137.5 1197.1 [] []
7 [6.6] 945.2 1020.7 [] []
8 [5.8] 221.5 290.1 [] []
9 [] 202.0 267.1 [] []
IDR 7 False [158.8, 2442.1, 1859.8, 1619.3, 1120.4, 1014.1, 284.3]
1 [39.6] 73.0 133.8 [81.8] []
2 [39.6] 173.0 248.2 [83.4] []
3 [9.1] 9.1 87.3 [] []
4 [] 134.4 199.6 [40.0] []
5 [10.7] 270.4 328.3 [90.0] []
6 [75.5, 89.1] 404.8 460.0 [117.2] []
7 [5.8] 91.1 159.0 [13.7] []
8 [9.1] 188.6 258.4 [17.9] []
9 [0.9] 139.2 203.0 [2.0] []
IDR 9 False [94.2, 208.5, 78.2, 317.6, 384.4, 153.1, 249.3, 202.0]
~~~

### ab8-39-0-0 on eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.598,"rss":[4096,29786112,29786112],"would_block":0,"expired_unsubmitted_datagrams":146,"submitted_after_deadline":2,"video_loss_recovery_requests":8,"errors":0,"stalledIntervals":3,"drops":["0"],"first200":[],"firstDisorder":[[17,32],[33,18],[19,34],[35,20],[21,36],[37,22],[23,38],[39,24],[25,40],[41,26],[27,42],[43,28],[29,44],[45,30],[31,46]],"inputGap":28,"packets":71947,"maxRtp":1328,"miss":146,"bad":0,"cc":7,"span":119.836,"gap":1066.61,"probePid":1785370,"probe":["h264,1280,720,3408"],"probeExit":0,"decode":7,"pid":"1776380 cap 1776397 log 1776464","window":119.15,"shared":43474,"total":43474,"holes":146,"frames":3391,"worst":1066.6,"p99":92.8,"kbps":5884,"vlc":"34844","pics":["4C6064D881","B273F74165","DD9DCBCA65"],"duration":"120.103"}
~~~

### ab8-39-0-1 off eth0 RTP H264 720p25 转 MPEG-TS/RTP h264 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.537,"rss":[2813952,29806592,29806592],"would_block":0,"expired_unsubmitted_datagrams":170,"submitted_after_deadline":0,"video_loss_recovery_requests":7,"errors":0,"stalledIntervals":3,"drops":["0"],"first200":[],"firstDisorder":[[17,32],[33,18],[19,34],[35,20],[21,36],[37,22],[23,38],[39,24],[25,40],[41,26],[27,42],[43,28],[29,44],[45,30],[31,46]],"inputGap":28,"packets":71649,"maxRtp":1328,"miss":170,"bad":0,"cc":7,"span":119.304,"gap":1066.62,"probePid":1785350,"probe":["h264,1280,720,3389"],"probeExit":0,"decode":7,"pid":"1776202 cap 1776220 log 1776282","window":119.15,"shared":43474,"total":43474,"holes":170,"frames":3385,"worst":1066.6,"p99":96.8,"kbps":5891,"vlc":"25236","pics":["1ED6D94D58","B19DBB2643","4AABC746D0"],"duration":"120.103"}
~~~

### 第 39 轮事件

暂停控制 1778439，供源 432408。以下先 0 后 1，分别列输入哈希、逐次过期和 IDR 时序。IDR 表每行依次为事件、视频 CC 跳变、下一连续 IDR 首末、编码器刷新日志和队列压力相对恢复的毫秒数。

~~~text
1777490 ready
forwarded 43474
43474 8ca6e4cfb20f2141c574785e2f8515722c1134ec96835549602c306920368cb6
43474 8ca6e4cfb20f2141c574785e2f8515722c1134ec96835549602c306920368cb6

categories 146 Counter({5: 113, 0: 23, 3: 10}) triggers 8
44 0 8.92 0 7.23
6 0 4.93 0 1.13
6 0 11.88 0 8.67
3 0 - - 2.82
6 0 5.04 0 2.91
14 10 15.55 0 9.73
14 0 10.45 0 7.21
42 0 8.61 0 5.43
11 0 14.07 0 5.36
outside 0
categories 170 Counter({5: 104, 3: 40, 0: 25, 2: 1}) triggers 7
42 0 5.34 0 2.85
4 0 7.31 0 6.06
2 0 - - 3.75
22 0 11.47 0 8.56
8 0 6.57 0 3.97
6 0 - - 6.66
22 0 10.85 0 6.55
44 41 87.83 0 7.11
20 0 15.16 0 11.68
outside 0

1 [8.9] 68.6 123.6 [33.7] []
2 [4.9] 67.5 159.2 [6.6] []
3 [11.9] 296.1 376.8 [13.4] []
4 [] 71.6 133.9 [] []
5 [5.0] 121.5 194.2 [4.9] []
6 [14.1] 269.4 351.0 [15.9, 110.9] [27.9]
7 [10.4] 177.9 230.9 [36.9] []
8 [8.6] 189.4 265.6 [22.7] []
9 [] 236.9 309.2 [14.6] []
IDR 7 False [114.7, 154.3, 364.9, 189.2, 336.9, 220.5, 257.0]
1 [5.3] 667.0 739.7 [] []
2 [7.3] 299.1 373.2 [] []
3 [] 1611.0 1675.9 [] []
4 [11.4] 1483.0 1562.3 [] []
5 [6.5] 832.2 920.1 [] []
6 [] 503.1 564.2 [] [57.9]
7 [10.8] 384.9 472.4 [] []
8 [10.1] 1596.5 1662.4 [] []
9 [15.1] 1013.0 1102.5 [] []
IDR 7 False [734.4, 365.9, 1550.9, 913.6, 461.6, 1652.3, 1087.4]
~~~

### ab8-40-0-0 on eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.755,"rss":[2240512,30437376,30437376],"would_block":0,"expired_unsubmitted_datagrams":170,"submitted_after_deadline":0,"video_loss_recovery_requests":9,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[[26,32],[34,27],[28,35],[35,29],[30,36],[37,31],[31,38]],"inputGap":0,"packets":73707,"maxRtp":1328,"miss":169,"bad":0,"cc":8,"span":119.74,"gap":297.58,"probePid":1796734,"probe":["hevc,1280,720,3506"],"probeExit":0,"decode":15,"pid":"1786654 cap 1786674 log 1786713","window":119.56,"shared":43515,"total":43515,"holes":169,"frames":3500,"worst":297.6,"p99":83.5,"kbps":6053,"vlc":"29396","pics":["A55E9865B0","488C3CA6B7","61709971F0"],"duration":"120.101"}
~~~

### ab8-40-0-1 off eth0 RTP H264 720p25 转 MPEG-TS/RTP hevc 1280×720 30fps 6Mbps CBR

配对观测，非无损验收。

~~~json
{"caller":true,"exit":0,"capture":0,"cpu":3.773,"rss":[2162688,30474240,30474240],"would_block":0,"expired_unsubmitted_datagrams":200,"submitted_after_deadline":1,"video_loss_recovery_requests":8,"errors":0,"stalledIntervals":2,"drops":["0"],"first200":[],"firstDisorder":[[26,32],[34,27],[28,35],[35,29],[30,36],[37,31],[31,38]],"inputGap":0,"packets":74710,"maxRtp":1328,"miss":199,"bad":0,"cc":9,"span":119.759,"gap":323.35,"probePid":1796654,"probe":["hevc,1280,720,3514"],"probeExit":0,"decode":14,"pid":"1786493 cap 1786516 log 1786631","window":119.56,"shared":43515,"total":43515,"holes":199,"frames":3506,"worst":323.4,"p99":77.1,"kbps":6139,"vlc":"31140","pics":["2BC0DA33D9","B9EAC4E05A","90047F89DC"],"duration":"120.101"}
~~~

### 第 40 轮事件

暂停控制 1788422，供源 448649。以下先 0 后 1，分别列输入哈希、逐次过期和 IDR 时序。IDR 表每行依次为事件、视频 CC 跳变、下一连续 IDR 首末、编码器刷新日志和队列压力相对恢复的毫秒数。

~~~text
1787310 ready
forwarded 43515
43515 ce8950da75c75d938f5bca519c505f2dcf795a57da8effddcbe159d06deaa7e6
43515 ce8950da75c75d938f5bca519c505f2dcf795a57da8effddcbe159d06deaa7e6

categories 170 Counter({5: 114, 0: 32, 3: 23, 1: 1}) triggers 9
16 0 31.47 0 6.05
27 0 30.51 0 29.94
24 0 2.5 0 1.69
9 0 10.76 0 8.84
22 0 7.99 0 5.76
27 24 4.83 0 3.41
23 0 11.66 0 8.55
16 0 6.22 0 4.17
6 0 19.75 0 8.08
outside 0
categories 200 Counter({5: 166, 0: 34}) triggers 8
22 0 5.64 0 3.48
45 0 20.25 0 19.08
25 0 - - 2.68
20 0 9.65 0 7.49
22 0 7.95 0 6.59
21 0 5.54 0 3.53
22 0 16.3 0 10.9
18 0 6.56 0 5.64
5 0 17.79 0 7.44
outside 0

1 [31.4] 98.5 152.4 [66.9] []
2 [] 215.9 268.8 [30.7] [25.7]
3 [2.5] 36.2 93.6 [6.0] []
4 [10.7] 96.4 158.8 [37.5] []
5 [8.0] 78.8 143.4 [45.2] []
6 [4.8] 40.0 119.0 [4.8] []
7 [11.6] 147.0 204.4 [45.4] []
8 [6.2] 75.6 151.5 [7.1] []
9 [19.7] 159.3 261.8 [21.5] []
IDR 8 False [121.0, 91.2, 148.1, 135.5, 114.2, 192.8, 145.3, 242.1]
1 [5.6] 909.5 962.5 [] []
2 [20.2] 393.6 447.1 [] []
3 [5.6] 5.6 65.2 [] []
4 [9.6] 1602.3 1652.4 [] []
5 [7.9] 1210.8 1263.6 [] []
6 [5.5] 1036.3 1106.0 [] []
7 [16.2] 524.4 581.4 [] []
8 [6.5] 64.1 143.0 [] []
9 [17.7] 1670.8 1765.6 [] []
IDR 9 False [956.9, 426.8, 59.6, 1642.8, 1255.7, 1100.5, 565.1, 136.5, 1747.9]
~~~

## 结论

| 轮次 | 编码 | off 过期 | on 过期 | off 其中 IDR | on 其中 IDR | on 请求数 |
|---|---|---:|---:|---:|---:|---:|
|33|H264|192|157|69|0|6|
|34|HEVC|126|238|13|112|8|
|39|H264|170|146|41|10|8|
|40|HEVC|200|170|0|24|9|
|合计|两种|688|711|123|146|31|

按日志整个会话 expired_unsubmitted_datagrams 核对逐项记录。边界 1 至 4 是随机访问单元相关包，5 是普通视频，0 无视频边界。普通视频 off/on 为 443/452，无视频边界 122/113。非 IDR 两类合计均 565，不代表每类相同。

四轮每轮两边输入 SHA-256 均相同，入口本身仍可能有缺包。第 34 轮增加 112，其中 IDR 差额 99。第 5、6 次暂停分别赶上 41、71 个 IDR 相关包过期，最后过期分别在恢复后 7.35、88.61 ms，而请求为 56.56、89.18 ms。交换端口第 40 轮反而减少 30。31 次 on 请求后直到该次恢复后 2 秒均未再过期，暂停窗口以外过期为零。第 39、40 轮按出口 CC 连续的 IDR PES 计，on 分别为 67、67，off 为 64、61。

第 33、34、39、40 轮复制 / 暂停 / 供源 PID 分别为 1758154/1758894/400392、1767286/1768899/416731、1777490/1778439/432408、1787310/1788422/448649。复制进程绑定 61888，逐包原样 sendto，交替变换两个目的端口的先后顺序。

依据 [RFC 4585 6.3.1](https://www.rfc-editor.org/rfc/rfc4585#section-6.3.1) 对帧内刷新开销的提示检查额外突发。此处为本地过期触发，无接收端 PLI。当前证据支持不同暂停与关键帧重叠程度造成过期计数波动，不支持当次主动刷新直接导致该次已发生的过期。不能排除此前刷新改变后续 GOP 分布，或持续无线拥塞下的影响。不能追溯前次已清理的逐包事件。保留现有恢复策略，不修改生产代码。
