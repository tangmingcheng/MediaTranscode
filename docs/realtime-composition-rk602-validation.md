# RKMPP 四源 H.264/HEVC RTP 转 720p30 H.264 VBR 8–12 Mbps、AAC 192 kbps MPEG-TS/RTP 出口诊断 rk602

基线 840b87cf，沿用 rk601 的独立 CLI。首轮及重入源、CLI、VLC 与监控命令见 [rk593 命令](realtime-composition-rk593-validation.md)，标识替换为 rk602。目标首轮执行 `bash run.sh >runner.log 2>&1`，runner 362377、源 362379/362380、CLI 362381、监控 362384；Windows 源 35716/27336、VLC 22244。VLC 原生第 1501 帧快照四格灰度标准差为 17.15、17.15、22.47、17.12。

目标机在首轮已启动后执行 `tcpdump -p -i eth0 -s 0 -U -w egress.pcap 'udp and dst host 192.168.96.122 and dst port 62024'`，PID 364716。抓包时间为目标机内核在 eth0 的软件观测时间。

四路 FFmpeg 自然退出 0；重入前独立 CLI 自然退出 1。scale_rkrga 报 `RGA blit failed: -24`，随后 av_buffersink_get_frame(video) 返回 -542398533。启动 shell 的软 FD 上限为 1024。按秒读取 CLI 的 /proc/362381/fd，13:54:20 为 33 个 FD、0 个 dmabuf；13:54:42 为 981/937，随后约 97 秒 dmabuf 数保持 937；13:56:29 最后一次为 1001/957。平台 errno 24 对应 EMFILE。补查目标机 dmesg，613930.308436 秒（dmesg -T 显示目标机时间 13:56:21）记录 rga_job: Failed to alloc release fence fd!，随后 request[6656000] abort、submit failed。时间位于本轮 CLI 运行末段。目标机 FFmpeg 源码 rkrga_common.c:1303–1305 将 c_RkRgaBlit 的非零返回值写入日志并返回 AVERROR_EXTERNAL。结合 [rk586](realtime-composition-rk586-validation.md) 同类错误，可定位到 RGA 提交时无法分配 release fence FD；是哪一个缓冲池占用最多描述符仍待查。稳定期没有观察到线性增长。

CLI 平均整机口径 CPU 22.276575%，峰值工作集 76894208 字节，encodedPacketsPushed=39719，末次 filtered_phase_ns=9070。VLC 经 RC 42120 quit；用 rk601 同一 silencedetect 命令分析本轮 received.ts，时长 118.21 秒，无持续 1 秒的静音报告。tcpdump 收到 99055 包，内核丢弃 0，RTP 序号断点 0。CLI 在重入前退出，未执行 reentry.sh，本轮无法判断重入发送迟醒，也未验证全失源持续输出。

出口解析命令为 `python3 parser.py egress.pcap`，临时解析脚本如下。

```python
import collections
import struct
import sys

def packets(stream):
    magic = stream.read(4)
    endian, scale = {bytes.fromhex(k): v for k, v in (
        ("d4c3b2a1", ("<", 1000)), ("a1b2c3d4", (">", 1000)),
        ("4d3cb2a1", ("<", 1)), ("a1b23c4d", (">", 1)))}[magic]
    _, _, _, _, _, link = struct.unpack(endian + "HHIIII", stream.read(20))
    assert link == 1, ("expected Ethernet", link)
    while True:
        header = stream.read(16)
        if not header:
            return
        sec, part, cap, orig = struct.unpack(endian + "IIII", header)
        data = stream.read(cap)
        assert len(data) == cap == orig
        start = 14
        while data[start-2:start] in (b"\x81\x00", b"\x88\xa8"):
            start += 4
        assert data[start-2:start] == b"\x08\x00"
        ip = data[start:]
        assert ip[9] == 17 and not (int.from_bytes(ip[6:8], "big") & 0x3fff)
        length = int.from_bytes(ip[2:4], "big")
        udp = ip[4*(ip[0] & 15):length]
        rtp = udp[8:int.from_bytes(udp[4:6], "big")]
        assert rtp[0] >> 6 == 2 and rtp[1] & 127 == 33
        pos = 12 + 4*(rtp[0] & 15)
        if rtp[0] & 16:
            pos += 4 + 4*int.from_bytes(rtp[pos+2:pos+4], "big")
        payload = rtp[pos:len(rtp)-(rtp[-1] if rtp[0] & 32 else 0)]
        assert len(payload) % 188 == 0
        yield sec*10**9 + part*scale, length, int.from_bytes(rtp[2:4], "big"), payload

def analyze(rows):
    pid = None
    record = None
    cumulative = 0
    previous = None
    gaps = 0
    window = collections.deque(maxlen=10)
    large = []
    for ordinal, (t, size, seq, data) in enumerate(rows):
        gap = 0
        if previous:
            gaps += (seq - previous[1]) % 65536 != 1
            gap = t - previous[0]
        for off in range(0, len(data), 188):
            ts = data[off:off+188]
            assert ts[0] == 71 and not ts[1] & 128
            if not ts[3] & 16:
                continue
            p = ((ts[1] & 31) << 8) | ts[2]
            payload = ts[5+ts[4]:] if ts[3] & 32 else ts[4:]
            if ts[1] & 64 and payload[:3] == bytes([0,0,1]) and 224 <= payload[3] <= 239:
                assert pid in (None, p)
                pid = p
                if record:
                    record['next_start_gap_us'] = (t-record['last_ns'])/1000
                    window.append(record)
                    if record['es_bytes'] >= 200000:
                        large.append(record)
                record = dict(first_seq=seq, first_ns=t, start_index=ordinal,
                              initial_ip_bytes=cumulative, es_bytes=0, max_gap_us=0)
                payload = payload[9+payload[8]:]
            if p == pid and record:
                record.update(last_seq=seq, last_ns=t, es_bytes=record['es_bytes']+len(payload),
                    span_ms=(t-record['first_ns'])/1e6,
                    span_ip_bytes=cumulative+size-record['initial_ip_bytes'],
                    datagrams=ordinal-record['start_index']+1)
        if record and ordinal > record['start_index']:
            record['max_gap_us'] = max(record['max_gap_us'], gap/1000)
        previous = (t, seq)
        cumulative += size
    print("RTP sequence breaks", gaps)
    for kind, records in [('large',large),('tail',window),('unclosed',[record] if record else [])]:
        for r in records:
            print(kind, ' '.join(f'{k}={v}' for k,v in r.items() if k != 'initial_ip_bytes'))
if __name__ == "__main__":
    with open(sys.argv[1], "rb") as stream:
        analyze(packets(stream))
```

