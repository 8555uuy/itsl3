# 下载引擎设计（借鉴 PCL2）

## 借鉴对象

PCL2（Plain Craft Launcher 2）是龙腾猫跃（LTCat）开发、面向 Windows 的知名 Minecraft 启动器，开源仓库为 `Meloong-Git/PCL`。其下载引擎的公开特点包括：自制多线程下载、单文件多线程、多下载源自动切换、断点续传并校验、首次下载失败后关闭多线程自动重试、多个源返回不同文件时选择正确者。itsl3 不复制其 VB.NET / WPF 代码，而是按这些公开行为在 C++/Qt 中重新实现。

## 流程

1. 获取版本清单（Mojang 官方，失败切换 BMCLAPI）。
2. 下载版本 JSON；遇到 `inheritsFrom` 加载器版本明确提示（v0.2 支持）。
3. 构建下载队列：client、libraries、natives、资源索引、资源对象；记录 SHA1、大小、候选 URL。
4. 本地 SHA1 校验命中则直接复用，不占并发槽位。
5. 单文件下载：>= 2 MiB 先按 4 个 Range 分片并发；失败关闭多线程降级单线程；`.itsl3-part` 断点续传；校验或网络失败换下一个源。
6. 所有源轮询完仍未成功：0.5 至 4 秒线性退避，整体重试 2 轮，之后终止并报出失败文件名。
7. 全部完成后解压 natives，刷新实例列表。

## 常量（v0.2.0-alpha，写死在源码）

| 项 | 值 | 位置 |
| --- | --- | --- |
| 文件级并发数 | 6 | `VersionRepository.cpp` `kMaxParallelFiles` |
| 分片阈值 | 2 MiB | `DownloadScheduler.h` 默认参数 |
| 最大分片数 | 4 | `DownloadScheduler.h` 默认参数 |
| 整体重试轮数 | 2 | `VersionRepository.cpp` `kMaxSourceRounds` |
| 单请求超时 | 30 秒 | `VersionRepository.cpp` |
| 重试退避 | 500 ms 起，封顶 4000 ms | `DownloadScheduler::retryDelayMs` |

## 与 PCL2 的差距

- 多源测速：已实现 `DownloadScheduler::rankSources` 排序并带单测，安装流程尚未接入实测延迟。
- 线程规模未开放设置。
- 无暂停 / 取消。
- 无多源并发比对（通过 SHA1 失败换源覆盖）。
- natives 解压依赖系统 tar / unzip，后续改内置 zip。