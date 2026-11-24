# RKMPP eth0 硬件发送时间戳对照

为定位四源发送超期，在独立 UDP socket 上核实 eth0 是否能测量驱动提交与硬件发送之间的时间关系。目标执行 `ethtool -T eth0`、`ethtool -i eth0`；st_gmac 报告 TX_HARDWARE、RAW_HARDWARE 及 PHC 0。通过 SIOCGHWTSTAMP 查询 flags/tx_type/rx_filter，初值为 0/0/0。临时用 SIOCSHWTSTAMP 设为 0/1/0，结束时恢复并读回 0/0/0。

Python UDP socket 设置 SO_TIMESTAMPING 为 TX_HARDWARE | RAW_HARDWARE | OPT_ID | OPT_TSONLY，向 192.168.96.122:64943 依次发送 64 个 1316 字节报文。每次在 sendto 前后读取 /dev/ptp0 动态时钟，读取 MSG_ERRQUEUE 的 SCM_TIMESTAMPING 第三个 timespec，随后等待 1 ms。每次只挂起一个请求，获得 64 个非零硬件时间戳；本次未逐项校验 ee_data。

| 同一 PHC 上的时间差（微秒） | 最小 | 中位 | 最大 |
|---|---:|---:|---:|
| 硬件发送时间戳减调用前读数 | 21.22 | 55.18 | 112.46 |
| 返回后读数减硬件发送时间戳 | −16.12 | −7.89 | 28.78 |

后一个区间跨过零。低负载诊断包括 Python 调用和读钟开销，无法量化四源生产发送线程可回收的时间，也不能据此提前下一报文的发送时刻。

生产 Linux adapter 在请求发送证据时订阅软件时间戳，由 socket 所属线程独占读取错误队列，用 ee_data 关联，并把 timespec[0] 标为 LinuxSoftwareRealtime。实流诊断若在同一 socket 增加硬件观测，必须按报文 ID 区分软件与硬件通知，独立保留 PHC 时间域，避免第二个消费者抢读或将硬件通知的零软件时间槽计入现有证据。本轮没有运行四源媒体验收。

## 双通知关联对照

在同一接口、目的地址、端口和报文长度上，独立 socket 再启用 TX_SOFTWARE、SOFTWARE 和 OPT_TX_SWHW。每轮发送 256 报，发送后非阻塞排空错误队列，最后继续排空 250 ms。第一轮每报后请求休眠 220 µs，第二轮无主动休眠。按 ee_data 的 0–255 配对，校验 ENOMSG、时间戳 origin、SND 类型、控制数据截断标志，以及软件和硬件时间槽。两轮分别收到 512 个通知，各有 256 个完整配对，无无效通知。两轮分别读回网卡配置 0/0/0。结果证明该驱动在独立 UDP socket 上可以为同一报文同时提供两类时间戳；尚缺四源生产负载下的配对覆盖率与超期报文数据。
