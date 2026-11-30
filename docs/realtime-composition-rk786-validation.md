# RK786 四源 RTP 至 H.264 3840×2160p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 的 C 入口和双端 HEVC 抓包

生产代码 9e6b081e，已重链 C 示例。沿用 [RK785](realtime-composition-rk785-validation.md) 的输入和接收配置，运行标识 rk786，VLC 用 RTP 42848、RC 42850，两端口均属 35660。目标源 1259504/1259505，C 示例 1259506，监控 1259507，Windows 源 15256/32236。四源自然退出 0，示例自行退出 1，未进入第二轮。VLC 以 RC stop、quit 结束。

Windows 执行 dumpcap -i 以太网 -s 96 -F pcap -f "udp and dst host 192.168.130.229 and dst port 61050" -a duration:390 -w composition-rk786-send.pcap（接口 GUID A0811EF8-0715-41D7-B26D-BA0B299F3086，PID 32312），目标执行 tcpdump -i eth0 -s 96 -w acceptance/rk786/recv.pcap 'udp and dst port 61050'（PID 1257315）。源结束后双方分别 Ctrl+C 和 SIGINT 完成落盘。两端各捕获 106331 个唯一 RTP 包，SSRC 591963925，捕获端均报告丢包 0。按 (timestamp, sequence, marker/payload type, UDP length) 排序并按网络字节序 IHBH 编码，双方 SHA-256 均为 549d49c9e1d6cffdecdeb58a941858414617f858bda85a8c6ea146bf9614199d。发送顺序连续，接收端相邻包有 78 处非顺次跳转，生产日志 rtp_reorder_gap 为 0。本轮未重现 RK785 的六个序号缺口。

首个 worker.failed 出现在节点 80（source_3.av_sync.video.rtp.control），原始错误 RTCP sender report NTP timestamp regressed。此检查位于 MediaRtcpSenderReportTracker::prepare 的活动 SSRC 路径。本轮只抓 RTP，无法从这些包判别旧 RTCP 报告迟到、发送端时钟回拨或其他处理顺序问题。失败状态 state=5、completion=5、elapsed_ms=105236、worker_errors=2。末次快照进程整机口径 CPU 21.042%，RSS 采样峰值 83779584 字节，最大绝对原始漂移相位采样 15874 ns。

VLC 录制约 99 秒，截断前未检出一秒以上静音。2972 帧，PTS 排序后最大间隔 4566 tick（50.73 ms）；播放器一次迟显 48 ms。按 WIN783 的缩略灰度方法，在已取得的活动段内各格 23/24/25/23 个近静止区间均对应源的低运动区间，固定偏移比较的源平均差最高 0.227。提取 rawvideo 的启动 DTS 两次非严格递增。不能据截断录制判定双轮通过。

目标脚本如下，采用已验证环境，执行 bash acceptance/rk786/run.sh。Windows FFmpeg 和 VLC 命令同 RK785，更换上述运行标识和输出端口。

```bash
source /opt/mt-tools/mtenv.sh
mtenv on
source /etc/profile.d/ffenv.sh
ffenv on
export PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/bin:$PATH
export LD_LIBRARY_PATH=/home/tang/MediaTranscode-composition-09093919/out/dependency-work/rk748-pool:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/mpp-lineage/build/mpp:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavutil:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavfilter:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavformat:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswresample:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libswscale:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/ffmpeg-retry/libavcodec:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-ffmpeg-cancel-20261118/lib:/home/tang/MediaTranscode-composition-09093919/out/dependency-work/prefix-mpp-cancel-eos-20261118/lib:/opt/mt-tools/gcc-12.4-native/lib64
cd /home/tang/MediaTranscode-composition-09093919/acceptance/rk786 || exit 1
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61030?rtcpport=61031&pkt_size=1200' >s0.out 2>s0.log & s0=$!
ffmpeg -hide_banner -nostdin -re -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -an -c:v copy -bsf:v h264_mp4toannexb -f rtp -payload_type 96 -rtpflags send_bye 'rtp://127.0.0.1:61040?rtcpport=61041&pkt_size=1200' >s1.out 2>s1.log & s1=$!
./sample 192.168.130.229 192.168.96.122 42848 >cli.log 2>cli-error.log & cli=$!
echo $s0 $s1 $cli >pids
(while kill -0 "$cli" 2>/dev/null; do ps -p "$cli" -o etimes=,pcpu=,rss=; sleep 1; done) >monitor.log & mon=$!; echo $mon >>pids
wait $s0; echo source0=$? >results; wait $s1; echo source1=$? >>results; wait $cli; echo cli=$? >>results; wait $mon
```
