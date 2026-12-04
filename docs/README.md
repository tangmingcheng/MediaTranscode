# MediaTranscode 中文使用文档

使用指南长期维护在 `guide/`，依据当前 CLI、公共头文件和示例更新。验收记录独立保存，历史文件路径保持不变。

| 任务 | 入口 |
| --- | --- |
| 文件与实时转码 | [CLI 转码](guide/transcode.md) |
| 动态增加、查询、删除输出 | [动态输出](guide/dynamic-output.md) |
| 2–4 路合屏与所选音频 | [合屏 CLI](guide/composition.md) |
| 当前 RKMPP SDK、运行和 C 接入 | [SDK 指南](guide/sdk.md) |
| 构建、打包与依赖 | [项目 README](../README.md)、[Windows 构建](../.agents/skills/building-with-vs2026/SKILL.md)、[部署说明](../deployment.md) |
| DAG 与模块边界 | [架构](../ARCHITECTURE.md) |
| 特定版本实测结果 | [验收记录入口](validation/README.md) |

先按指南使用，再按包内 `VERSION.json`、`VALIDATION.md` 和校验清单核对版本与实测范围。示例地址、端口、码率与预算须按实际源和部署调整。

维护约定：参数、语法或示例变化时同次更新对应指南；打包变化更新 deployment.md；逐轮实际命令、测量和失败诊断写入独立验收记录，不把验收脚本作为教程。
