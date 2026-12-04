# 合屏当前验收覆盖与收尾顺序

## 2026-12-04 四源交付完成

生产源码 `bc0a5dda` 完成 [Windows 4K30](realtime-composition-win859-drain-validation.md)、[RKMPP 4K30](realtime-composition-rk860-drain-validation.md) 与 [RKMPP 静态库 C 示例](realtime-composition-rk861-c-validation.md) 验收。最终归档独立解包后，[4K30 CLI](realtime-composition-rk862-unpacked-cli.md) 和 [720p30 C 示例](realtime-composition-rk863-unpacked-c.md) 均通过四源双轮 120 秒、全失源黑屏静音、重入恢复及调用方停止排空。两项发送超期均为零，VLC 各有一次 45 ms、48 ms 迟显。长期运行稳定性与短于 200 ms 的冻结仍超出本轮画面证据范围。[交付路径与校验](../deployment.md)

## 2026-12-03 修订包复验

r4 归档的独立 CLI 已通过 RK832 双轮四源 4K30、全失源黑屏静音、重入和调用方停止。发送超期和工作线程错误均为零，VLC 有一次 41 ms 迟显。开发库已从同一归档解包验证。[运行与接收](realtime-composition-rk832-validation.md) · [库清单与链接验证](rkmpp-58412733-r4-package-inventory.md)

同一 r4 归档的 C 示例已通过双轮四源 720p30 实流验证。两轮全部停源后均输出黑屏和静音，重入后恢复；调用方停止退出 0，发送超期和工作线程错误为零。VLC 有一次 45 ms 迟显。[C 示例验收](realtime-composition-rk833-validation.md)

## 单源跨代时钟与发送尾部

a9415190 已在 Windows 与 RKMPP 完成双代单源 4K30 实测。两端的 RTP 序号及 RTCP 累计值连续，跨代视频 PTS 分别前进 1.184 秒和 1.177 秒，PCR 分别前进 1.182 秒和 1.141 秒。两端最后停源仍因 ProgressTimeout 退出 1。

RK836 第一代的末两个编码 AU 大小依次为 68439、68498 字节，接收网卡对应载荷为 68439、47642 字节；撤销时有 17 个数据报已物化但尚未提交。删去末 AU 后严格解码通过。WIN835 两代也都只在末 AU 严格解码失败，输入末 VCL 与原片逐字节相同。跨平台修复重点是已开始发送的编码单元在代际切换时如何完整提交，以及延迟的编码尾帧如何排空。[Windows 线端证据](realtime-single-av-win835-clock.md) · [代际排空契约](realtime-single-av-generation-drain.md)

Windows H.264 NVENC 的第二代首帧已分别验证输入、编码包与线端载荷。WIN837 在相同 token 下发出非 IDR；fea9ec25 的 WIN838 首包带 SPS、PPS 和 IDR。两代分别从仅一帧和仅三帧的线端前缀启动全新解码进程，四项均严格解码通过。末次停源仍超时，VLC 录像的音频严格解码失败。[修复前](realtime-single-av-win837-first-encoder-packet.md) · [修复后](realtime-single-av-win838-first-idr.md)

## 2026-12-02 已验证版本与剩余回归

| 范围 | 当前证据与状态 |
|---|---|
| 当前 RKMPP 解包交付 | 58412733 的包内 C 示例 720p30 和独立 CLI 4K30 均通过双轮实流。网卡及 VLC 音视频严格解码通过，已匹配活动段未检出约 200 ms 以上额外冻结，VLC 迟显各一次。[归档路径](../deployment.md) · [C 接收](realtime-composition-rk807-receiver.md) · [CLI 接收](realtime-composition-rk808-receiver.md) |
| RKMPP 四源合屏交付 | 版本 9e6b081e 的解压 C 示例输出 1280×720p30，独立 realtime CLI 输出 3840×2160p30。两者均通过双轮原片、全部失源、重入和音频验证。[发布目录与归档](../deployment.md) |
| 独立单源音视频 | 分支修订 67f80dc9 已修复已审计原生 AAC 的三键容量并核算编码节点元数据；Windows 和 RKMPP 在活动期均持续编码，发送期限超限 0。RK816 接收网卡完整捕获的音视频严格解码通过。两端停源后仍因无进展超时退出 1。WIN823 同代 44100 Hz 采样区间的末端在编码输入、提交、产包、下游提交四处分别为 5292014、5291008、5288960、5288960。编码器已提交与已产包相差 2048 样本（46.44 ms），关闭时报告两帧，未记录 EOF/Flush 或排空完成。输入抓包重组的 5168 个 AAC AU 均与原片前 5168 个逐一匹配，原片末 AU 未出现在输入抓包。首个视频 BYE 比音频 BYE 早 1.057 ms。输出端 5125 个 AAC 包严格解码通过，末张 H.264 图像损坏；VLC 录像提前结束。[WIN823 输入与输出尾段对照](realtime-single-av-win823-validation.md)。WIN824 第二源在首轮 BYE 后 120 ms 到达，第二代锁钟后 1.055 秒出现 AAC 包时间线不连续，未输出可播放媒体。[双轮单源重入](realtime-single-av-win824-reentry.md)。WIN826 在 d1758fbf 重新打开 AAC 实例后恢复第二代音视频；同一输出 SSRC 重置序号，内层视频 PTS 从 118.994 秒回到 0.992 秒，VLC 最大迟显 118.036 秒，末次停源仍超时。[WIN826](realtime-single-av-win826-reentry.md)。源码复核：单源进入 ProgressTimeout 后以失败原因结束输出并停止运行时。连续输出排空计划只在 composition 下创建，且要求 CallerStop。单源 BYE 只标记所列 SSRC 离开；仍需区分退出原因和编码器尾帧排空。[RFC 3550 §6.6](https://www.rfc-editor.org/rfc/rfc3550#section-6.6)。当前交付包仍为 58412733。[Windows](realtime-single-av-win815-validation.md) · [RKMPP](realtime-single-av-rk816-validation.md) · [VLC 尾包对照](realtime-single-av-win814-validation.md) |
| 独立纯视频与动态输出 | c8c86996 修复新编码组绑定。显式 100 ms 双平台均曾超期。自动预算下，RKMPP 完成三路运行、退役和第四路重加，发送超期 0；Windows WIN821 在第三路运行后因共享发送期限失败；WIN822 同规格复验中三路均正常退役，第四路重加后进入运行态，四路录像的已对齐区间均未检出约 200 ms 以上额外冻结，前两路分别有一次 21/25 ms 迟显。[WIN822 画面和抓包](realtime-dynamic-win822-validation.md)。WIN821 的间歇性失败仍待复现。源结束后两端 CLI 均超时退出 1。[RKMPP 自动预算](realtime-dynamic-rk820-validation.md) · [Windows 自动预算](realtime-dynamic-win821-validation.md) · [RKMPP 显式预算](realtime-dynamic-rk818-validation.md) · [Windows 显式预算](realtime-dynamic-win819-validation.md) |

RK804 使用最新生产库重新链接原始 C 示例。1280×720p30 双轮四源、两次黑屏静音、重入恢复及调用方停止通过。VLC 记录一次 46 ms 迟显；三段重入边界未能完整对齐原片。[C 入口](realtime-composition-rk804-validation.md) · [接收与逐格运动](realtime-composition-rk804-receiver.md)

RK805 使用同一 C 示例将输出画布设为 3840×2160。真实四源双轮、全失源黑屏静音、重入恢复、调用方停止及音视频严格解码通过。活动期可对齐区段未检出约 200 ms 以上额外冻结，VLC 有一次 46 ms 迟显。[发送](realtime-composition-rk805-validation.md) · [接收](realtime-composition-rk805-receiver.md)

WIN806 在隔离 Release 构建完成双轮 4K30 合屏。发送期限及工作线程错误均为零。VLC 录像严格音视频解码通过，活动期可对齐区段未见约 200 ms 以上额外冻结，记录一次 45 ms 迟显。HEVC 输入缺参考告警保留。[运行](realtime-composition-win806-validation.md) · [画面与音频](realtime-composition-win806-receiver.md)

RK802 使用当前构建目录 CLI 完成两轮四源输入、全失源及重入，未加临时 AAC 改动。VLC 快照确认活动期四格、失源全黑，选中音频恢复且严格解码通过。第二轮活动期约 165.93 秒的 I 帧严格解码失败，发生段缺少线端 TS 对照。该轮未通过，未据此生成新包。[目标机记录](realtime-composition-rk802-validation.md) · [画面和音频](realtime-composition-rk802-receiver.md)

RK803 在同一构建目录 CLI 上通过双轮四源重入、全失源黑屏静音、选中音频恢复及严格解码。两端网卡已捕获的共同 TS 前缀哈希一致；接收网卡完整 TS 与 VLC 录像均通过视频和音频严格解码。在可对齐活动段未发现持续 200 ms 以上的额外冻结。RK802 的间歇性异常仍保留。随后 RK804、RK805 和 WIN806 分别完成 C 入口及 Windows 实流复验。[RK803 运行](realtime-composition-rk803-validation.md) · [接收分析](realtime-composition-rk803-receiver.md)

下文保留早期分项及其原始版本的验收边界。

核验日期：2026-11-16；生产源码ce71265d，归档基线a65a027a。两位未参与实现的独立智能体已给当前合屏范围整体SOURCE PASS；QUALITY_SCORE维持84/100。源码、C有限边界与双平台功能回归已完成，剩余实证不因此视为通过。下表为当前结论，后附历史记录保留当时原错，不重复列作当前未实现项。

| 覆盖项 | Windows | RKMPP | 当前边界或剩余事项 |
|---|---|---|---|
| 2/3/4源、异构、黑屏、重入 | r436/r449四源及选中源完整重入，早期源数记录保留 | rk422–425覆盖源数；rk445四源及选中源完整重入，rk450四源120秒/全黑 | 不重做全部源数排列；rk450本轮无重入 |
| HEVC CBR 8Mbps、TS/UDP | r436功能证据保留 | rk438诊断版本功能通过 | 后续共享逻辑已由r449/rk450同规格四源回归；不追加编码/协议全排列 |
| HEVC CBR 8Mbps、TS/RTP | r243等历史三源有限证据 | rk439四源120秒、四格/全黑、正常停止 | rk439不宣称本轮重入 |
| H264 VBR目标8Mbps、范围8–12Mbps、TS/RTP | r449最新共享源码四源120秒及选中源完整重入，成功水位、正常停止 | rk445实际prepared授权/首AU/成功水位及完整重入；rk450最新共享版本活动输出正常停止 | 两端caller_stop/exit0；不以未复现关闭rk427 |
| 选中音频失源/恢复与内容对应 | 既有失源恢复；r452联合输入/输出取证取得有限内容对应及SR基准归因 | rk426近静音/恢复；rk456有限内容对应与SR归因通过，尾部约1.267秒未覆盖 | r452不代表首次有效输出、重入、全程分位数或长稳 |
| C公共入口与生命周期 | 共享mapper/session已整体源码双审 | rk430–434配置寿命、负例、ABI、旧头实流；rk446正预算不足、rk448 RUNNING回调早停及外部release通过 | 本范围有限C门禁已闭合；rk448 encoded0，不冒称C消费者持续出流后回调停止或深层部分准备回滚 |
| 既有非合屏链路回归（原阶段一要求） | 当前共享版本VideoOnly/AudioVideo/动态多输出对应记录待补 | 同样不能用合屏内纯视频源替代独立链路回归 | 最小补单源及动态增删/复用/归零，不扩全排列，不改变旧EOF语义 |
| 最新停止语义与资源收尾 | r449 caller_stop/exit0，账本329191平衡归零 | rk450 caller_stop/exit0，账本208140平衡归零 | 账本不是RSS/VRAM总预算；短程内存观察不证明长期稳定 |

r452：110秒整段音频全源独立相关0.998703404，其他间隔至少1秒局部峰最高0.070474925；输入AAC在实际Skip Samples对齐后5291008样本与参考逐位相等，参考末992样本未覆盖。25组视频/音频SR给出输入基准偏差208.771–208.791ms；六个视频标记采样对应输出内容偏差225.805ms，扣除输入基准后的残差17.014–17.034ms。这是Windows本轮有限内容证据，范围不是全程误差置信区间，不把发送端基准差归为引擎故障。r451约230ms候选保留为此前仅输出捕获不足以归因的记录。

原计划明确MPEG-TS/RTP、H264/HEVC与CBR/VBR覆盖，未明确编码×RC×UDP/RTP全笛卡尔积。因此H264 CBR、HEVC VBR以及所有UDP扩展组合不增加为强制收尾门禁。既有原规格源始终120秒、至少1280×720/30fps/约8Mbps，不缩小失败复现条件。历史flash/beep的p95/p99及每小时数值目标保留其适用范围，未找到原合屏明确继承时不自动新增硬门禁。

优先顺序：RKMPP有限内容联合取证已由rk456留出段消歧；核查BYE触发代次清理的音频尾部缺失，并补原计划明确要求的最新单源VideoOnly/AudioVideo与动态多输出回归；利用既有有界来源诊断收敛rk427/rk454真实期限失败及失败后CLI未退出，并补持续运行可靠性证据，不能用无限重复无故障轮次代替根因；明确真实线端证据边界，目前sender delivery_evidence仍not_proven，接收完整性不是NIC发送服务曲线。最终按已约定范围汇总结论；若新增功能修复，重新双独立源码审查及受影响平台回归。当前整体SOURCE双审和有限C门禁不再重复列作未完成。

r437不是已证实AV故障；rk433旧单源ProgressTimeout不是已证实ABI破坏；合屏全部失源保持输出是目标行为，不能要求普通RTP源结束必然自动EOF。原目标的显式停止或全部可信结束后关闭仍保留；普通RTP失源不等于可信EOF。动态输入、动态布局、混音和跨源拍摄时刻同步不在范围内。rk450压力5、HEVC输入告警及其他历史原错仍保留，不由最终errors0掩盖。

依据：[原计划](realtime-video-composition-plan.md)、[r449](realtime-composition-r449-windows-validation.md)、[rk445](realtime-composition-rk445-validation.md)、[rk450](realtime-composition-rk450-validation.md)、[C门禁](realtime-composition-c-api-current-gates.md)、[r452](realtime-composition-r452-input-clock-validation.md)、[质量评分](../QUALITY_SCORE.md)、[总进度](../plan.md)。

## 历史阶段记录（当时状态，当前结论以上表为准）

## r440新增失败（2026-11-16）

Windows新共享版本四源H264 VBR/RTP已执行，首轮约93秒因audio等待缺失video144ms导致原deadline过期而exit1；最新回归为FAIL，不覆盖旧r131/r133的有限通过。优先核共享AV scheduler排序证明合同，不能把该失败误记为rk427 sender失败或FFmpeg问题。RKMPP该编码矩阵可继续取得独立平台证据，整体仍未完成。见[r440](realtime-composition-r440-windows-validation.md)。

## rk441更新

H264 VBR目标8/范围8–12Mbps、720p30 MPEG-TS/RTP四源、全黑和选中源完整120秒重入已取得RKMPP功能证据，CLI caller_stop/exit0、errors0。pressure19、系统UDP错误增量及delivery not_proven保留，不判整体可靠性通过。见[记录](realtime-composition-rk441-validation.md)。

## r443共享进度回归

9cac2eb0 Release四源H264720p30 VBR目标8/范围8–12Mbps MPEG-TS/RTP及选中源完整120秒重入功能回归通过，四张VLC原生图确认，CLI caller_stop/exit0，errors/pressure/deadline_misses0、账本348326归零。r440原参数本轮通过，但无专门水位放行计数，不宣称已穷尽原失败所有时序；rk427、内容A/V、长稳及RKMPP进度授权仍未闭合。18临时文件与七PID已清理。见[r443](realtime-composition-r443-windows-validation.md)。

## 50993608 收尾核验

RKMPP完成合同复用接入经双独立源码审查通过并本地提交；目标增量构建中，未宣称实流通过。剩余门禁保持：实际prepared授权/完整AU/成功水位提交、当前共享修改的Windows回归、rk427期限失败与持续运行可靠性、接收端内容A/V和线端证据、C接口RUNNING回调及正预算不足准备失败、最终整体双审与QUALITY_SCORE。已有2/3/4源和编码/协议功能记录继续有效，不扩充全笛卡尔积。

## rk445 更新

50993608原规格四源H264 VBR/RTP及选中源完整120秒重入功能检查通过；实际prepared授权、首完整AU及成功水位放行已有正例，caller_stop/exit0、账本归零。压力6和HEVC告警保留，详见realtime-composition-rk445-validation.md。优先继续最新共享代码Windows回归和C有限残项，不把本轮通过等同rk427或内容同步关闭。

## rk454–rk456最新证据

rk454复现不可变期限失败seq45337，随后CLI未退出，强制清理exit137。独立因果复核确认TAT加法一致、跨78次提交，不将整批activation间隔误称单包调度停顿；尚未定位根因。rk455因临时脚本CRLF启动失败已中止清理，不是依赖缺陷。rk456原规格四源完整120秒、四格/全黑、caller_stop/exit0，未复现期限失败，不关闭rk454；现有批次诊断归档。

rk456输入SR基准偏差210.771–210.791ms；六点内容偏差213.583ms。110秒相关存在周期近峰，但未参与拟合的112–118秒留出段相关0.998944463，另一候选要求不存在的120.480–126.480秒输入，故有限内容对应/SR归因PASS，残差2.791–2.812ms。该范围非全程统计。输出末非零118.518980秒，按映射约末1.267秒源音频未体现；BYE在18:46:19.441触发共享clock invalidation/purge是待证候选，不能直接认定全部64AU差额归于purge。Windows同类共享路径需审查，本机FFmpeg保持不变。

详见[rk454](realtime-composition-rk454-content-validation.md)、[rk455](realtime-composition-rk455-validation.md)、[rk456](realtime-composition-rk456-validation.md)。

## rk457：尾音清除路径已由owner实证确认

13a7d57c仅增加purge前有界取证，经最终双独立SOURCE PASS、RKMPP8核增量8项exit0。原规格四源完整120秒及全黑/正常caller_stop通过，sender无失败，不关闭rk454。BYE触发purge时实际有55个旧代候选/56320样本，mapped5225635..5281955，next_output5226496，pending_cancelled0，证实已绑定待播放尾媒体被清；头部可能部分消费，不把全部56320计成丢失。已保存原始行，38项临时文件/9PID清理。修复尚未实施。

设计范围经两独立复核：源组整体closing/drain/purge/reacquire符合原各源独立要求；不新增同一A/V源成员独立重建能力。实施前明确实际FIFO全holder控制、最后视频提交终点与旧新代有界交接。Windows FFmpeg不变，共享修复后做同规格Windows回归。见[rk457](realtime-composition-rk457-validation.md)、[BYE排空调查](realtime-composition-sender-bye-drain-investigation.md)。
