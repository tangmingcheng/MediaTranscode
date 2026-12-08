# 动态增删 RTP 输出

在发布包根目录运行。第一个地址是本机输入网卡，第二个是接收端地址，初始输出与动态输出使用同一个接收端。示例监听 H.264 RTP 61884（PT 96，90 kHz），初始 HEVC 输出发往 6200，1920×1080、25 fps、CBR 6 Mbps。

```sh
./bin/rkmpp_beta_minimal 127.0.0.1 127.0.0.1 --maximum-wire-residence-ms=100
```

省略两个地址时沿用绑定地址 192.168.130.229、接收地址 192.168.96.122。出口驻留预算单位为毫秒，省略或填 0 由 planner 规划。会话运行后在标准输入逐条输入：

```text
list
add h264 6204 baseline
list
remove 2
```

用 add 实际返回的 output_id 替换 2。端口用于 RTP，相邻端口用于 RTCP。add 的第三个参数是编码 profile。返回 OK 表示操作已受理，从事件或 list 确认 RUNNING 或 RETIRED。BUSY 表示尚未受理，等待前一次操作完成后重新提交。Ctrl+C 请求停止会话。
