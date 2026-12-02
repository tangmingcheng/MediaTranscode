# RK802 四源混合 H.264/HEVC RTP 至 H.264 3840×2160p30 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 的 Windows 接收记录

接收前 UDP 42860 和 TCP 42862 空闲，启动后均属于 VLC PID 33500。两轮源全部结束后，由调用方停止 CLI。复核 VLC 身份，经 RC stop、quit 结束接收。录像 300122824 字节。

~~~text
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk802-vlc.log --extraintf=rc --rc-host=127.0.0.1:42862 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk802-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk802-received.ts}}" --sout-keep rtp://@:42860' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
D:/VideoLAN/VLC/vlc.exe --no-one-instance -I dummy --ignore-config --no-media-library --vout=dummy --avcodec-hw=none --no-audio --video-filter=scene --scene-format=png --scene-ratio=1 --scene-width=480 --scene-replace --scene-path=D:/Code/MyCode/MediaTranscode/out/acceptance --scene-prefix=composition-rk802-verify-S --start-time=S --stop-time=E --play-and-exit file:///D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk802-received.ts
~~~

离线快照参数 S/E 分别取 20/22、126/128、170/172、263/265 秒。四个快照中，第 20 秒四格灰度标准差分别为 14.2、14.2、16.2、14.2；第 170 秒为 16.8、16.6、18.7、16.3。126/263 秒两张快照全帧亮度均为 0。两个有效源阶段均显示四格内容，两个全失源阶段均为纯黑。

## 画面连续性与码流错误

宽容解码得到 8091 个画面，缩至 128×72 后划分四格，将每格 64×36 灰度序列同原片对照。全屏连续黑场帧区间为 [3540,4043)、[7747,8091)。首轮有内容的低运动区段（至少 6 个帧间隔）每格分别 31、29、31、32 段，匹配区间内对应原片的最大平均运动量分别为 0.225、0.231、0.229、0.222/255。第二轮左下格第 3568–3576 帧（相对第二轮起点），原片在该输入偏移 +31 帧后已到末帧。单帧对照与原片第 3599 帧相符，属失源过渡。原片具有重复画面，尤其右下格不同源时刻可匹配同一画面；片头、源尾和个别匹配不足的过渡段不能作为未卡顿证据。有效匹配区间未确认 RK799 类型的明显额外冻结。实时 VLC 有一次迟显 43 ms。

严格解码失败。单线程解码最后成功的帧 n=4979，相对 PTS 165.896322 秒。下一视频包（第 4980 帧，I 帧，59213 字节）的 TS PTS 为 166.329667 秒，相对本流开始 0.400000 秒为 165.929667 秒。解码器报 error while decoding MB 37 25, bytestream -11，随后 concealing 26412 DC, 26412 AC, 26412 MV errors in I frame，严格解码退出 −1094995529。该错误处于第二轮重入后的有效源区间，距离录像结束约 104 秒。没有 RK802 网卡到达的 TS 抓包，无法归因于编码输出、传输或 VLC 接收重封装。逐帧运动检查和两轮画面均不能替代码流完整性判定。本轮接收视频完整性未通过。

## 音频

AAC 严格解码退出 0，null 输出曾报告非单调 DTS。以 −60 dB、持续至少 1 秒为阈值，仅检出两次静音。116.382041–134.674875 秒静音 18.292834 秒，随后恢复有声；253.654603–269.652222 秒静音 15.997619 秒，延续至结尾。该结果验证了失源和重入的音频行为；未独立证明持续 A/V 漂移。

~~~text
ffmpeg -nostats -threads 1 -v info -xerror -i composition-rk802-received.ts -an -vf showinfo -f null -
ffprobe -v error -select_streams v:0 -show_entries packet=pts_time,size,flags -of csv=p=0 composition-rk802-received.ts
ffmpeg -v error -threads 8 -i composition-rk802-received.ts -map 0:v:0 -an -vf scale=128:72:flags=area,format=gray -fps_mode passthrough -f rawvideo -
ffmpeg -v error -threads 8 -i test-continuous-120s.mp4 -map 0:v:0 -an -vf scale=64:36:flags=area,format=gray -fps_mode passthrough -f rawvideo -
ffmpeg -v error -xerror -i composition-rk802-received.ts -vn -af anull -f null -
ffmpeg -hide_banner -nostats -i composition-rk802-received.ts -vn -af silencedetect=n=-60dB:d=1 -f null -
~~~
