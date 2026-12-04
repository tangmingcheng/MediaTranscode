# WIN849 逐包共享仲裁诊断

基点 `bad30068`，独立工作树 `out/win849`。仅增加可观测字段，不改变 FIFO、TAT、截止、permit、唤醒或提交策略。

## 依据与边界

WIN849 序号 15667 在 wait 返回至提交观测之间约 1.093 ms 后超过截止 94.4 µs。原记录不能区分首次进入 TrySubmit 与共享仲裁拒绝后的 worker 重入。[WPA CPU Analysis](https://learn.microsoft.com/en-us/windows-hardware/test/wpt/cpu-analysis) 区分 Running、Ready、Waiting；[Linux event tracing](https://docs.kernel.org/trace/events.html) 使用调度切换事件还原运行关系。本次复用状态机分支与已有时钟采样记录原因，不另造调度算法；这些用户态时间仍包含执行与调度延迟，不能替代内核调度证据，也不能据此宣称纯 mutex 等待时长。

## 字段与寿命

- `arbitration_generation/sequence` 标识单个物理数据报；generation 或全局序号变化才清零，初始化、激活新批和 purge 仍沿原观察对象重置。不会在同包 WaitReservation 重试时清掉计数。
- `try_submit_count` 与首/末 TrySubmit 时刻区分首次进入和重复进入；共享仲裁尝试、获准，以及 active、non-head、TAT 分支拒绝分别计数。active 与 non-head 可同时成立，计数不可相加当作总拒绝次数。
- 共享拒绝保留既有调用时刻与返回 notBefore，并记录下一次 TrySubmit 重入时刻和次数；generation permit 的预约前与提交前尝试、重试分别计数，提交前重试同样记录 worker 重入。
- 时刻全部为原输出 master-clock 纳秒，复用已有 `now` 或原 permit 采样；未加入新的时间采样，不混用 steady-clock。拒绝时间是传入仲裁器的样本，不是 mutex 获取完成时间。末次拒绝与末次重入分别保留，若又拒绝但尚未重入，两者不构成配对区间。
- 固定计数与 optional 时间，不保留包、不按包分配或输出日志。计数饱和或时钟回退标记 incomplete，不影响生产错误。仅通过已有失败记录、最差成功记录及批次最差样本输出。

## 验证状态

静态核对所有原调度分支及共享锁边界，未改变返回值中的 permit/notBefore；新增旗标只反映锁内既有判断。待双独立源码审查、既有全量构建及原规格动态实流复验，当前不能声称运行通过。
