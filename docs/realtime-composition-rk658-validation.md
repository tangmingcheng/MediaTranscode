# RK658 四源 H.264/HEVC 至 4K30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP

统一 AU 验证、访问单元遍历和 TS 参数集解析的 Annex-B 前缀查找。参照 [FFmpeg startcode](https://github.com/FFmpeg/FFmpeg/blob/master/libavcodec/startcode.c) 的候选过滤思路，以有界 memchr 定位 0x01 后检查前导零。通用 span 无需额外 padding，保留四字节前缀优先、查找下界及完整验证后才调用 visitor 的语义。

目标机临时 bench.cpp 穷举长度 0–10、字节集 {0,1,2}、from 从 0 到长度加一，对照原逐字节查找的存在性、offset、size，1018595 项均一致。ffmpeg -nostdin -v error -i /home/tang/test-continuous-120s.mp4 -map 0:v:0 -frames:v 1 -c:v copy -bsf:v h264_mp4toannexb -f h264 frame.h264 导出 33385 字节首帧。g++ -O3 -std=c++20 -I../../src bench.cpp -o bench && ./bench：每组扫描 800 次，旧/新/新/旧分别 94493/9275/9270/94306 ns 每次，校验和均为 408000，退出 0。单帧的加速不能推导端到端收益。

目标 Release 增量 30/30 成功。按 [RK656](realtime-composition-rk656-validation.md) 运行同规格四路 FFmpeg、realtime CLI 与 VLC，轮号改为 rk658。目标机 setsid nohup bash run.sh </dev/null >runner.log 2>&1。启动器 1058549、源 1058552/1058553、CLI 1058554、监控 1058556、Windows 源 37472/4960、VLC 16040。出口 50 Mbps、驻留 100 ms。首个视频 AU 完成三个前缀，发布到提交累计 75.018997 ms，提交完成到复用恢复累计 0.120169 ms。尾部 21996 TS 字节、17 报，媒体服务 3.628160 ms，RTCP 余量 0.015360 ms。从预测可发送时刻 2644743577 ns 到截止 2645804283 ns 仅剩 1.060706 ms。节点 96 以 pending_media 拒绝，缺 2.582814 ms。CLI 自行退出 1；目标源清理退出 255；无重入。平均整机 CPU 42.708333%，峰值工作集 53469184 B，末次 filtered_phase_ns=11338，接收 TS 为 0 字节。两名独立审查者均通过源码切片；这次实流未通过发送期限，跨平台新切片实流需另验。
