# RK747 自动启动窗口与四源复验

自动 TS 合屏从已准入的最大原子线上工作量和部署出口速率计算 encodedReservationLead，激活时采用该值。显式部署上限沿用原契约，启动前仍核验编码前缀服务下界。目标 MPP 560734e83 的 mpp_enc_impl.c:2800 受最大重编码次数限制；super_frame_retry_bits 是触发重编码的阈值。官方依据见 [Rockchip MPP 开发指南](https://github.com/rockchip-linux/mpp/blob/develop/doc/Rockchip_Developer_Guide_MPP_EN.md)。本轮两个独立审查者对清除未使用变量后的代码均给出 PASS。目标机增量 Release 构建成功，Windows 同规格运行未验证。

媒体命令与 RK738 相同，将 rk738 替换为 rk747。首次同步补丁因末行上下文空白被截断未应用；恢复原空白后 git apply --check 和应用成功。CLI 539756，源 539754/539755、17312/36836，VLC 25280，监控 539758/539759。实际 selected_ns=admitted_ns=2112808320，prepared_ns=39756653。2.113 秒是本规格预卷代价，不能当作端到端时延测量。CLI 约 9 秒退出 1：MPEG-TS access unit has no transport service window，视频 dispatch_ns=8741682634、service_start_ns=8989117729，窗口过期 247435095 ns；该单元 57340 B。游标 30 构建 454558345 ns，四次帧归还合计 438269096 ns；尚未证明两事件直接因果关系。平均 CPU 单核口径 241.26%，峰值工作集 72736768 B，droppedBuffers=0。目标机源清理退出 255；VLC 录制 852956 B，两张原生快照。未达到重入和持续 A/V 漂移验收。本次只证明新窗口被选中，未证明 RK746 的大帧在同时重入时成功发送。
