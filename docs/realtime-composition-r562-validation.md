# r562 Windows 四源 NVENC 跟踪

复用 [r553 六条命令](realtime-composition-r553-validation.md)，运行标识改为 r562，CLI 在 Nsight Systems 2024.6.2 的 nsys.exe 下启动，参数为 profile --trace=nvvideo --sample=none --cpuctxsw=none --output=D:/Code/MyCode/MediaTranscode/out/acceptance/composition-r562-api，后接完整原 CLI 命令。VLC PID 25608、工具 PID 30860、四源 21164/30868/15648/24148。外层 Start-Process 的 CPU、内存采样属于工具进程，不作为 CLI 指标。工具返回 1。VLC 接收文件 0 字节，未进入重入、画面和漂移验证。四个源按 PID 清理，VLC 通过 42120 RC quit 关闭。

nsys export --type=sqlite 导出本轮 nsys-rep。CLI 原始错误位于报告内的进程输出：Thread32Next failed native=0 entry_size=28 enumerated_threads=6594 process_threads=119。HEVC 输入另有 Error constructing the frame RPS。NVVIDEO_ENCODER_API 共 43 条记录（含跟踪开始与结束标记），nvEncEncodePicture 仅一次 15595 ns，无 nvEncLockBitstream 记录。无法由此定位 r560 的失败帧。

Windows 平台适配器所需数据为当前进程的线程数。修改为 TH32CS_SNAPPROCESS 快照匹配当前 PID 后读取 cntThreads，遇到 API 失败仍报告原错误，快照使用 RAII。两位独立审查均通过。依据为 [微软 PROCESSENTRY32W 文档](https://learn.microsoft.com/en-us/windows/win32/api/tlhelp32/ns-tlhelp32-processentry32w)。r562 使用修改前的程序，验收结论为失败。
