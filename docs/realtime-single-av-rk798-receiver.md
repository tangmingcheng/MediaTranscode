# RK798 单源 H.264/AAC RTP 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps TS/RTP 的 Windows 接收结果

接收端位于 T-ROG。启动前确认 UDP 42868 与 TCP 42870 空闲。执行以下命令后，UDP 42868 及监听 TCP 42870 均属于 VLC PID 37584。两次目标 CLI 运行共用同一接收实例。

~~~powershell
$p=Start-Process -FilePath 'D:/VideoLAN/VLC/vlc.exe' -ArgumentList '--no-one-instance --verbose=2 --network-caching=1000 --file-logging --logfile=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk798-vlc.log --extraintf=rc --rc-host=127.0.0.1:42870 --rc-quiet --snapshot-path=D:/Code/MyCode/MediaTranscode/out/acceptance --snapshot-prefix=composition-rk798-native- --snapshot-format=png --sout "#duplicate{dst=display,dst=std{access=file,mux=ts,dst=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-rk798-received.ts}}" --sout-keep rtp://@:42868' -WindowStyle Hidden -PassThru; Write-Output "VLC_PID=$($p.Id)"
~~~

获知第二次 CLI 已结束后，以 PID、命令行中的本轮录像路径及 RC 端口所属进程核实身份，向 127.0.0.1:42870 依次发送 stop、quit。VLC 日志正常关闭，进程已退出。最终 composition-rk798-received.ts 为 0 字节，可供解码的帧数为 0。没有可提取 VLC 原生快照的画面，无法测量内容冻结、PTS、播放迟显或音画漂移。本轮接收未通过。
