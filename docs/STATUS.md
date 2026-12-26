# 实现状态

## 当前版本：v1.2.2（2026-12-26）

当前仓库最新版本为 **v1.2.0**（程序内版本号 `1.2.0`，标签 `v1.2.0`）。下方保留自 v0.2.0-beta 起的逐条历史实现记录，最近版本的要点如下：

- **v1.2.0（2026-12-26）**：插件路线大一统与代码/仓库精简（外观与内置功能不变）。
  - **移除旧 QML 插件路线**：删除 `PluginView`、`PluginPageHost.qml`、独立 `QQmlContext` 动态加载分支、`plugin:` 页面路由、`m_pagePlugins`/`m_suspendingPages`/`m_hosts` 及 `manifest.entry` 字段；插件包统一为 `main.js`（默认 `"main.js"`）导出 `apply(ctx)`。`quick-launch` 用新路线重写为 2.0.0（声明式页面 + `ctx.ui.openDialog` Mod 速管 + `patchNode` 局部刷新），`jvm-tuner` 升至 2.1.0。
  - **精简 `ctx.host` 冗余桥**：删除 `PluginHostApi`（含重复的旧 `CallbackLaunchHook` 与 `ctx.host`），`PluginHostServices` 改为纯回调结构体独立存放；新增 `ctx.instances`（实例/账号/Mod 按权限访问）、`ctx.storage`（私有 KV）、`ctx.shell.openUrl`（仅 http/https）三个轻量 scope，`ctx.hasPermission` 开放给 JS 自检。
  - **声明式 UI 增强**：`ctx.ui.patchNode` 支持 `children` 子树局部更新（新回调独立编号段不冲突）；`input` 节点新增可选 `live: true` 实时输入回调（默认失焦触发不变）。
  - **死代码清理与网络优化**：删除 `Backend` 无人调用的 `scanJava`/`searchMods`/`searchContent`/`modUpdatesFor` 与冗余 `modResults` 状态副本；删除 `PluginManager` 死属性 `officialPlugins`/`registryBusy`/`registryStatus`、死方法 `installOfficialPlugin` 与多余的 `installFlowFinished` 信号转发（同时修正失败时给市场传 `true` 的小瑕疵）；安装/卸载直接 `stopJsRuntime` 简化生命周期；文件监听空列表不再调用 `removePaths`。更新检查与市场请求设置 `AlwaysNetwork` 防止 Qt 本地缓存返回旧清单。
  - **仓库整理**：官方插件源码从 `examples/plugins/` 迁至 `plugins/src/`；`examples/plugins/hello-itsl3` 重写为新 API 模板；`plugins/packages/` 只保留当前 3 个在售签名包；清理未使用的 `app-icon-256.png` 与 CMake 多余头文件搜索路径。

- **v1.1.0（2026-12-26）**：插件系统持续推进与应用图标修复。
  - **应用图标**：新增 `BrandMark` 蓝底六棱柱多尺寸图标资源（`resources/icon.ico` 16~256px 内嵌进 Windows `.rc`、qrc 内嵌 16~128px PNG 并在 `main.cpp`/`objectCreated` 给 `QWindow` 设置多尺寸 `QIcon`），修复任务栏/窗口无图标（单张 256×256 在 X11 会生成 65538 个 CARDINAL 超出请求上限导致 `_NET_WM_ICON` 为空，改用 16~128 多尺寸后解决）。
  - **插件自动热重载**：`PluginManager` 集成 `QFileSystemWatcher`（目录监听负责增删改结构 + 文件监听负责内容修改，跳过 `storage`/`data`/`packages`/依赖与隐藏目录），450ms 防抖调用 `reloadPlugin`，内部安装/卸载/重载用引用计数守卫屏蔽自身文件事件；插件管理页新增开关并持久化 `plugins/autoReload`，暴露 `autoReloadCount`。
  - **命令系统与命令面板**：新增 `PluginCommandHub`/`PluginCommandScope`（`ctx.commands.register` 返回 disposer、`execute`、`list`，生命周期自动注销，跨引擎 JSON 封送与 5s 预算）；`Ctrl+K` / `Ctrl+Shift+P` 或顶栏「命令」胶囊打开命令面板（`CommandPaletteDialog.qml`），支持搜索、键盘导航、`×`/Esc/遮罩关闭，内置页面跳转与插件管理快捷操作。
  - **剪贴板**：新增 `ctx.clipboard.writeText/readText`（非 GUI 环境安全降级）。
- **v1.0.3（2026-12-26）**：修复陶瓦联机无法互通的问题。实测 Terracotta v0.4.2 内置 4 个默认公共引导节点全部失效（`public.easytier.top`/`public2.easytier.cn` DNS NXDOMAIN，`etnode.zkitefly.eu.org` 不再重定向返回普通网页），界面「房间已就绪」仅表示本地核心运行、EasyTier 实际未接入公共网络。现 `TerracottaManager::hostRoom/joinRoom` 支持传 `public_nodes` 参数给核心 `/state/scanning`、`/state/guesting`，联机页新增「公共节点」输入框（默认填实测可连通的 `udp://boi.de5.net:11010`，记忆用户设置，提示房主与好友须一致及备用节点）。
- **v1.0.2（2026-12-26）**：修复 G1 启动参数导致 JVM 无法创建而崩溃的问题。`LaunchCommandBuilder` 与官方插件 `jvm-tuner` 均注入实验性参数 `G1NewSizePercent` 却未在其前加 `-XX:+UnlockExperimentalVMOptions`（自定义参数里补加解锁也因排在后面报 `The unlock option must precede 'G1NewSizePercent'`）。现两处均前置解锁参数（Java 24 `UseCompactObjectHeaders` 同步处理）；`jvm-tuner` 发布 2.0.2 并更新官方市场 `plugins.json` 签名清单，存量 v1.0.1 可直接在市场「更新」插件解决插件侧参数；补充参数顺序与插件钩子回归测试。
- **v1.0.1（2026-12-26）**：弹窗易用性与界面反馈修正。移除顶栏「AI 已开 / AI 已关」胶囊（`aiHub` 仅保留在设置页作为第三方插件 `ctx.ai` 的全局闸门，启动器本身不内置 AI 助手）；21 个弹窗补齐右上角统一 `×` 关闭按钮，市场详情/插件源管理/实例备份等补齐底部关闭按钮，查看类弹窗允许点击外部遮罩关闭，Mod/整合包与版本详情子页右上角也加 `×`；修复 `installPluginPackage` 覆盖安装后未销毁旧 JS 运行时导致仍跑旧代码/旧权限的缺陷（补回归测试）。

- **v1.0.0（2026-12-25）**：插件系统质变版。底座升级为 DSH/Cordis 风格：`ctx.provide/get/inject` 服务栈与依赖注入（依赖就绪才启动、栈顶服务注销自动回退、嵌套 `inject` 副作用分组精准回收、依赖恢复自动重注入）、8 种事件模式与托管定时器；高自由度能力（`ctx.server` 本机 HTTP/WebSocket 网站服务默认 `127.0.0.1`+随机令牌、`ctx.processes.exec` 异步 Shell、扩展 `ctx.fs` 与 `files.fullAccess`、20 项权限风险分级、开发者完全信任模式）；新增独立「插件市场」（多源聚合、分类/标签/精选/搜索/排序、内联或 URL Markdown README、权限风险预览、一键/批量更新队列、源启停与公钥验签、离线缓存）；声明式 UI 渲染器修复内置 `data` 属性冲突并完善行布局与定向刷新；官方插件聚焦上架 `easy-server` 1.0.0（Vanilla 一键开服）并升级 `jvm-tuner` 至 2.0.1；移除 `waitForStarted` 阻塞、增加 JS 回调超时/异常熔断。已知如实边界：JS 与宿主同进程运行，Qt 6.4 不支持对正在执行的纯同步 `while(true){}` 做抢占式硬中断（超时结果可拦截并熔断）。

- **v0.3.0（2026-12-23）**：无边框窗口（自绘最小化/最大化/关闭、拖动、双击最大化、四边四角缩放）、关闭时玻璃碎裂动画；实例页左侧「文件夹」分组（按默认版本目录与外部目录归类）；参照 PCL2 的自动方块图标（整合包自定义 `PCL/Logo.png`、快照/远古/Forge/Fabric/NeoForge 等）与自定义图标（写 `PCL/Setup.ini` 的 `Logo` / `LogoCustom` 与 PCL2 互通），首页启动卡与实例列表同步图标。
- **v0.4.0（2026-12-25）**：QML 插件系统 Phase 2（`.itslpack` 包导入与官方源下载、独立 `QQmlContext` 不暴露 `backend`、权限弹窗与 `PluginHostApi` 鉴权、官方包 Ed25519 签名与本地包风险提示、加载失败熔断卡片、`plugin:<id>` 挂载到侧边栏「扩展插件」分组）；模组搜索支持 Modrinth / CurseForge 源切换、CF 模组前置依赖递归安装与 CF 整合包安装；内置 PCL2 中文词条映射（约 1.18 万条）支持中文搜英文 Mod；接入 MCIM 镜像与 cfwidget 兜底；底层新增 `ILaunchHook` / `LaunchHookRegistry`。
- **v0.5.0（2026-12-25）**：托管 `QProcess` 启动游戏、控制台与日志实时写入 `logs/<实例>-<时间>.log`、关闭启动器不杀游戏、首页/实例页「运行中」徽标与一键终止、非零退出/崩溃报告自动收集并弹崩溃诊断窗口（摘要/建议/一键校验修复/转诊断页）；Java 版本上下限区间匹配与 Java 8/11/16/17/21 下载、32 位 Java 与大内存拦截、物理内存提醒；全局与实例双层 JVM/游戏参数、GC 模式、`log4j2` 参数、自动进服、离线皮肤与披风、启动前后命令、启动最小化、独显优先、启动命令预览与 `.bat`/`.sh` 导出、版本隔离可开关（natives 始终隔离）；Mod 支持 Quilt/NeoForge/Forge（mods.toml/mcmod.info）元数据与图标、Modrinth SHA-1 检查更新与一键全部更新、多选批量启停/删除与拖拽安装；整合包默认导出标准 Modrinth `.mrpack`（含 sha1/sha512，反查不到的 Mod 放 `overrides/mods/` 保底），本地导入支持 `.mrpack` / CurseForge / HMCL / MultiMC / MCBBS 五种格式。
- **v0.5.1（2026-12-25）**：插件系统 Phase 3——`launch.hook` 权限开放 QML 启动钩子（`host.registerLaunchHook(fn)`，可注入 `jvmArgs`/`gameArgs`/`environment` 或返回 `cancelled` 拦截启动，接入 `GameLauncher::buildCommand` 对真实启动/命令预览/脚本导出同时生效，JS 抛错跳过不阻断游戏，禁用/卸载/覆盖安装立即注销钩子且插件常驻）；宿主权限从 4 项扩到 10 项（新增 `game.control`、`instances.open`、`mods.read`、`mods.manage`、`accounts.manage`、`launch.hook`）；官方签名插件源上架「快捷启动面板（quick-launch 1.0.1）」与「JVM 参数调优助手（jvm-tuner 1.0.1）」。

## 历史迭代详细记录（v0.2.0-beta 起）

### v1.2.2 多源择优更新与自动化发布脚本
- 修复 jsDelivr `@main` 分支缓存偶发停留在旧版 `update.json`（实测卡在 1.1.0）导致更新检查误判的问题：`checkForUpdates` 并发请求 GitHub Release 固定资产源（`releases/latest/download/update.json`）、raw 与 jsDelivr 三源，用 `UpdateFeed::pickBestManifest` 选出版本号最高的合法清单。
- 新增 `scripts/release.py`（纯 Python 标准库，内置 RFC 8032 Ed25519 签名，零第三方依赖）与 `scripts/release.ps1` 封装：自动算 SHA-256 与签名、生成 `update.json`（含 zip 与便携 EXE 双字段）和公告、上传 Release 资产（含 `update.json`）、回下载验签、自动 purge jsDelivr 缓存并轮询回读三个源确认版本一致后才算发布完成。


### v1.2.1 便携单 EXE 与应用内手动选择更新
- Windows 发布同时提供便携单 EXE（`itsl3-x.y.z-win64.exe`）与 zip。单 EXE 双击即运行，无安装/注册表/快捷方式；首次释放到 `%LOCALAPPDATA%\itsl3-portable\runtime\<tag>` 并写入外部 EXE 路径标记，后续启动直接拉起缓存中的程序。
- 更新策略取消后台自动下载（移除 `update/autoDownload` 开关与逻辑）：检测到新版本只弹更新弹窗，由用户点「更新」（下载并校验 SHA-256/Ed25519 后重启安装）或「不更新」（跳过该版本）。
- `update.json` 新增 `exeDownloadUrl` / `exeSha256` / `exeSize` / `exeSignature`：单 EXE 模式优先下载新 EXE 并用 PowerShell 脚本原地替换用户手中的外部 EXE 后自动拉起新版；zip 模式继续走原 zip 原地覆盖流程。


1. 核心库可在无 Qt 环境编译；测试覆盖离线玩家名、UUID 位格式、Java 版本推荐、镜像 URL、下载分片 / 降级 / 源排序、并发与分片数钳制、zip 安全解压（拒绝 `..`、绝对路径、盘符）、启动参数、版本继承合并和崩溃规则。
2. 原版安装流程是实际网络实现，不是模拟数据：版本清单 -> 版本 JSON -> 客户端与库 -> 资源索引 -> 资源对象 -> natives 解压。
3. 下载引擎借鉴 PCL2：
   - 文件级并发（默认 6，可在设置页调为 1–16）；
   - 单文件多线程（文件 >= 2 MiB 时按 Range 分片，默认 4，可调 1–8，1 表示关闭）；
   - 首次失败自动关闭多线程并降级单线程重试；
   - 所有下载源轮询完仍未成功时线性退避重试 2 轮；
   - 每个文件按 SHA1 校验，失败换源重下；本地已通过校验的文件直接复用；
   - `.itsl3-part` 临时文件断点续传，服务器不支持 Range 时自动从头重下；
   - 支持暂停 / 继续 / 取消：暂停等待在途分片落盘，继续复用 `.itsl3-part`，取消清理临时文件与状态；
   - 下载前对可用源测速排序（`sourceRanking`），自动模式按延迟优先选择下载源。
4. 加载器与版本继承：`VersionJson::resolve` 合并 `inheritsFrom` 链（同名库由子版本覆盖、参数追加、客户端 jar 回退到根父版本、保留子版本 id）；下载页支持 Fabric / Quilt / Forge 加载器一键安装（Fabric / Quilt 走 meta 配置，Forge 走官方安装器无界面模式 `--installClient`，支持进度映射与取消清理）。
   - 平台规则抽为 `LaunchRules`（os 名称 / 架构 / 版本正则 / features，安装与启动共用），原生支持 Windows / Linux / macOS 与 x86 / x64 / arm64，natives 分类器按平台与位数选择（对齐 PCL2 的 `McJsonRuleCheck`）。
   - 启动主 jar 对齐 PCL2：Forge / NeoForge 1.17+ 使用 `BootstrapLauncher`，原版由 Forge 的 srg 模块提供，不再把父版本 `1.20.1.jar` 放进 classpath（否则报 `Module minecraft ... _1._20._1` 冲突）；主 jar 不存在时不加入 classpath。
   - Fabric / Quilt 库只有 `name + url`、没有 `downloads.artifact.path`，`VersionJson::mavenPath` 由 Maven 坐标推导库路径（与安装期共用）。
   - `--width / --height` 通过 `has_custom_resolution` 特性启用。
5. 游戏启动解析新版 arguments 和旧版 minecraftArguments；支持 Java、内存、分辨率、离线账号和外置登录注入（`-javaagent:authlib-injector.jar=<yggdrasil 根地址>` + `--userType mojang`；LittleSkin 真实账号已在 Linux 实机跑通）。
6. QML 页面包括首页、实例、下载、Mod 搜索、账号、诊断、提问题、设置；下载页显示进度、文件数、实时速度、暂停 / 继续 / 取消。
7. UI（v0.2.0-beta 二次改版，现代扁平 · 三层底色）：侧栏为独立白色面板（宽 204px，右侧 1px 发丝描边），内容区浅灰 `#f4f5f7`，卡片纯白 `#ffffff`，深色对应 `#14171c` / `#0f1115` / `#171a20`；卡片 12px 圆角 + 1px 描边 + 两层向下偏移的柔和阴影，控件统一 8px 圆角、36px 高度（主按钮 44px）；字号整体上调一级：页面标题 21px Bold、卡片标题 16px Bold、行标题 / 正文 14px、次级 13px、提示 12px，正文不再使用 11px；三级灰阶加深（主文字 `#161a22`、次级 `#4d5563`、提示 `#7b8392`）；导航选中态改为浅主题色底 + 左侧短竖条；首页左列 328px：启动面板顶部显示当前实例图标 + 名称 + 类型 / Java / 内存摘要，最近日志卡片填充剩余高度（取消原先中间的大片空白），右列实例列表行高 60px、图标带描边底块，卡片底部补一行操作说明；主按钮带主题色光晕；首页仅“启动游戏”为蓝色，实例页只有当前选中实例的“启动”为蓝色，其余为浅底色 / 幽灵按钮；自绘控件（AppCard / AppButton / NavButton / AppComboBox / AppSpinBox / AppSwitch / AppProgress / Field / Badge / Callout）按同一套 token 重写；图标使用 Lucide 线性图标集（ISC，24 网格 / 2px 描边）；侧栏品牌区只保留 `itsl3` 字样与 `BrandMark` 标志（以主题色绘制六棱柱，斜杠用侧栏底色镂空）；游戏图标直接使用 PCL2 仓库的草方块资源（`Images/Blocks/Grass.png`，打包为 `assets/blocks/grass.png`，由 `GameIcon` 显示在实例列表、实例页与版本列表）；Mod 搜索并入下载页，作为“版本下载 / Mod 搜索”分段标签（侧栏共 7 项：首页、实例、下载、账号、诊断、提问题、设置）；Modrinth 图标多为 WebP，Windows 部署需随 Qt 一并带上 imageformats/qwebp（windeployqt 默认包含）；`Backend::readLatestLog` 提供最近日志读取。
8. 设置项持久化修复：QSettings INI 读回的布尔 / 整数在 `Backend::setting` 中按默认值类型归一化，避免 `"false"` 被 QML 当作真值。
9. 内置 zip 解压（miniz）：不再依赖外部 `tar` / `unzip`。
10. 完整 Qt/QML 应用已在 Linux（Qt 6.4.2）编译链接；Xvfb 实机窗口验证全部页面浅色 / 深色、下拉、分页筛选、主题色切换、账号创建、下载暂停 / 继续 / 取消与下载进度，无 QML 警告或错误。
11. 核心与 Qt 应用单元测试（`itsl3_core_tests`、`itsl3_app_tests`）通过。
12. 端到端实测：rd-132211（760 个文件）与 1.20.1（3653 个文件）均安装完成；二次安装全部校验复用；暂停 / 继续 / 取消流程实测通过。
13. 启动联调（Linux + Xvfb + Java 17 + llvmpipe）：1.20.1 原版、Fabric 0.20.1、Forge 47.4.32（完整原版库与资源 + Forge 78 MB 依赖）均实际启动进入主菜单；Forge 经真实启动器界面点击实例“启动”进入，加载界面显示 `Mod loading complete - 2 mods loaded`，主菜单显示 `Forge 47.4.32 / Minecraft 1.20.1 / MCP 20230612.114412 / 2 mods loaded`。
14. 外置登录联调（2026-12-20，Linux + authlib-injector 1.2.8）：账号页填入 LittleSkin 认证服务器（`https://littleskin.cn/api/yggdrasil`）、真实账号邮箱与密码、authlib-injector.jar，点击“登录并添加账号”后端到端成功——账号列表出现角色 `TestPlayer`（标记“外置登录 / 当前使用”），右上角胶囊与首页账号下拉同步，密码框自动清空，`accounts.json` 仅保存令牌（不保存密码）；点“启动游戏”后 Java 命令行带 `-javaagent:...authlib-injector.jar=https://littleskin.cn/api/yggdrasil`，游戏日志 `Environment` 行 `authHost` 已被重写为 LittleSkin、`sessionHost / accountsHost` 走本地 `127.0.0.1:46567` 代理，`Setting user: TestPlayer`，主菜单左下角显示 `Minecraft 1.20.1/LittleSkin`。

15. 账号头像与默认语言（2026-12-20）：
   - 外置账号头像：`AccountStore` 按认证服务器根地址推导皮肤站头像 `<origin>/avatar/player/<角色名>`（LittleSkin 实测返回 100×100 WebP），`Backend::prefetchAvatars` 异步拉取后用 `QPainterPath` 圆形裁剪并缓存到 `cache/avatars/<sha1>.png`（128px，`avatarFile` 带文件修改时间防止旧图缓存）；`AccountAvatar` 组件显示圆形头像（右上角 22px 胶囊 + 账号列表 40px），离线账号及加载失败回退首字母。未采用 QML Canvas/ShaderEffect 方案（Qt 6.4 下 Canvas 在动态重绘场景发虚，ShaderEffect 内联着色器需编译的 QSB 资源）。
   - 默认简体中文：实测 1.20.1 客户端不识别 `--lang` 参数（`Main` 的 OptionParser 无 lang 选项），改为启动前 `ensureDefaultLanguage`：实例 `options.txt` 缺少 `lang:` 行时补写 `lang:zh_cn`（1.11 之前按 `releaseTime` 使用 `zh_CN`），已有 `lang:`（玩家自选语言）不覆盖；新版参数格式仍附带 `--lang zh_cn` 供支持的版本使用。首次运行的欢迎/辅助功能引导页在 1.20.4 前恒为英文（Mojang 已知问题 MC-259206），点 Continue 后的主菜单已为中文。

16. 实例设置（2026-12-20）：实例页每行新增“设置”，弹窗可改显示名称、Java 路径、内存上限、窗口宽高（留空/0 跟随全局），保存到 `instances/<id>/instance.ini`；启动时按实例覆盖全局参数，实测 `-Xmx2048m --width 1280 --height 720` 生效；实例列表显示自定义名称。
17. 下载中心扩展（2026-12-20，借鉴 PCL2 分类）：下载页分为 版本下载 / Mod / 光影 / 整合包；Mod 与光影按目标实例自动匹配 MC 版本与加载器（Quilt 兼容 Fabric），安装到 `instances/<id>/mods` 或 `shaderpacks`，Mod 会递归安装必需的 Modrinth 前置依赖；整合包支持搜索 Modrinth 并安装 `.mrpack`（自动安装对应原版与 Fabric / Quilt / Forge 指定版本、复制 overrides / client-overrides、下载索引文件并生成继承加载器的整合包实例）；兼容 Modrinth API 新版 `files[].url` 字段。
18. 数据目录健壮性（2026-12-20）：默认数据目录不可写时自动回退到可写候选（AppData → LocalAppData → 用户目录 → 程序旁 data），设置页支持自定义数据目录（重启生效，写入系统级 QSettings）；版本 JSON / 资源索引 / 下载文件 / 整合包写入失败的错误提示补充具体路径、错误原因、磁盘剩余空间与处理建议。

19. 微软正版登录（2026-12-20）：账号页新增“微软正版登录”卡片，采用 OAuth 2.0 设备码流程（公开客户端 `c36a9fb6-4f2a-41ff-90bd-ae7cc92031eb`，`consumers` 租户，`scope=XboxLive.signin offline_access`）：后端请求设备码并展示 8 位代码、打开 `microsoft.com/link` 验证页、复制代码、取消；每 5 秒轮询令牌（处理 `authorization_pending` / `slow_down` / `expired_token` / `access_denied`），成功后依次走 Xbox Live `user.auth.xboxlive.com` → XSTS `xsts.auth.xboxlive.com`（XErr 映射中文提示）→ `login_with_xbox` → `/minecraft/profile` 读取角色名、UUID 与当前皮肤。账号按 UUID 合并/更新并选中，访问令牌（`expiresAt` 24h）与微软刷新令牌均经 `AccountStore` 用 DPAPI（Windows）/ 开发回退加密持久化；启动前若令牌 5 分钟内过期或缺失则自动 `refresh_token` 续期并重走认证链，失败时提示“重新登录”且不启动游戏；正版启动 `userType=msa`。皮肤头像从皮肤纹理 `(8,8)` 的 8×8 头部区域裁出 128px 圆形 PNG 缓存（右上角胶囊与账号列表）。修订 `publicAccount` 统一剔除 `token`/`refreshToken` 防止泄漏。

20. Java 运行时管理与自动下载（2026-12-20，借鉴 PCL2）：
    - 新增 `JavaRuntime` 纯逻辑（解析 `java -version` 输出识别版本 / 厂商、按推荐主版本选择最合适 Java）与 `JavaCatalog`（Adoptium API v3 查询当前系统 / 架构的 Temurin JRE，解析下载地址、SHA-256、大小）；`JavaManager` 异步扫描启动器下载目录、手动指定路径、`JAVA_HOME`、`PATH` 以及各平台常见 JDK 目录，逐项执行 `java -version` 探测并去重，按主版本排序返回列表（路径、版本、厂商、来源、是否启动器下载）。
    - 设置页“Java 与启动”卡片改为 Java 管理：显示“自动选择（推荐）”与全部检测结果，点击切换默认 Java（写入 `launch/javaPath`，空值表示自动）；提供 Java 8 / 17 / 21 一键下载按钮、进度条与状态文本；新增 `Backend` 的 `javaList / javaScanning / javaDownloading / javaProgress / javaStatus / javaSelected` 属性及 `rescanJava / downloadJava / selectJava` 接口。
    - 下载链路：Adoptium API → 下载 `.itsl3-part`（带进度）→ SHA-256 校验 → 解压 zip（Windows 用内置 `ZipArchive`，Linux/macOS 调用 `tar`）→ 移动到 `runtimes/java-<feature>` 并在失败时清理临时文件；已存在可用的同版本运行时会直接复用。Windows 下探测与下载子进程使用 `CREATE_NO_WINDOW` 避免弹出控制台窗口。
    - 启动前校验与自动准备：自动模式按实例 MC 版本调用 `bestPathFor`，优先精确匹配、其次略高版本、仅在版本不足或缺失时自动下载对应运行时，完成后自动继续启动（`m_pendingLaunchVersionId`）；扫描未结束时等待 `scanFinished` 再决策；手动指定路径若不存在则提示并回退自动，若主版本低于需求则中止启动并提示到设置页切换或下载；手动选择高于需求的 Java 允许继续使用。
    - 实测（Xvfb + 隔离数据目录）：检测到 Java 17（PATH）与 Java 20（JAVA_HOME）；点击 Java 21 下载完成 52 MB Temurin JRE，`runtimes/java-21/bin/java -version` 输出 `21.0.13.1`，列表出现“Java 21 · Eclipse Adoptium · 启动器下载”；选择 Java 17 后启动需要 Java 21 的测试实例被版本校验拦截并弹出提示且不产生游戏日志；切回自动选择后使用已下载 Java 21 启动；删除可用 Java 21 后在仅检测到 Java 17 / 20 的新数据目录点击启动，自动下载 Java 21 并自动启动测试实例，日志输出 `ITS_L3_JAVA_VERSION=21.0.13.1`、`ITS_L3_JAVA_HOME=.../runtimes/java-21`；指定不存在的 Java 路径时提示后回退自动并成功启动。新增核心 / 应用单元测试覆盖版本解析、匹配算法与 Adoptium 响应解析；截图 `27-java-manager.png`、`28-java-mismatch.png`。
    - 未覆盖：Windows 实机下载（含 zip 解压、`CREATE_NO_WINDOW`、Temurin JRE 在 Windows 下的执行）、ARM64 / x86 架构实机验证；Java 8 / 17 按钮仅在 Adoptium API 层确认可用，未逐个完整下载验证。

21. 版本管理与文件修复（2026-12-20，借鉴 PCL2）：
    - 新增 `InstanceFiles`（纯 Qt Core）：ID 校验（非空、≤64 字符、拒绝路径分隔符 / Windows 保留字符与设备名 / `.` `..`）、重命名、复制、删除。重命名同步重命名 `versions/<id>` 与 `instances/<id>`、`<id>.json` 与 `<id>.jar`、更新 JSON 内的 `id`，并扫描其它版本 JSON 更新指向旧 ID 的 `inheritsFrom` / `jar`，任一步失败回滚；复制自动生成 `<id>-copy` / `<id>-copy2` 并复制版本与实例目录、更新副本 JSON 与文件名、清除副本的 `instance/name` 与 `instance/favorite`；删除递归移除版本目录与实例目录并汇报被占用的目录。
    - `Backend` 新增 `renameInstance / copyInstance / deleteInstance / toggleFavorite / repairInstance / dismissRepair` 与 `repairRunning / repairProgress / repairStatus / repairReport` 属性；`VersionRepository::refreshInstalled` 读取 `instance/favorite` 并将收藏实例稳定置顶。进行下载 / 安装 / 文件校验任务期间禁止重命名、复制、删除；存在加载器子实例时拒绝删除基础版本并提示具体实例名；重命名同步更新待启动 / 待扫描的记录。
    - 新增 `GameRepair`：按 `VersionJson::resolve` 合并后的 JSON 与 `LaunchRules` 过滤结果构建校验任务（客户端 jar、全部库 artifact、natives 分类器、资源索引与资源对象），逐项比对文件大小与 SHA-1（每文件检查后让出事件循环）；缺失 / 损坏文件经 `DownloadSource` 官方与镜像候选下载 `.itsl3-part`，校验通过后原子替换，失败自动换源；资源索引缺失时先下载索引再展开资源；完成后重新解压旧版 natives，输出检查总数、修复数与失败清单。
    - 实例页新增每行“更多”菜单（收藏 / 取消收藏、重命名、复制实例、校验并修复文件、删除实例）、收藏徽章与置顶、重命名对话框、删除确认对话框（列明将删除的 `versions/` 与 `instances/` 路径并提示共享 libraries / assets 不删除）；新增文件校验与修复进度面板（进度条、状态文字、失败项、关闭按钮）。新增 Lucide 图标 `star` / `starFilled` / `pencil` / `copy` / `wrench` / `moreHorizontal`。
    - 实测（Xvfb + 隔离数据目录，含真实库与资源）：收藏写入 `instance/favorite=true` 并置顶显示“已收藏”；复制 `1.20.1` 生成 `1.20.1-copy`（目录、JSON id、jar 名正确，副本实例设置清除名称与收藏）；重命名 `1.20.1` → `1.20.1-renamed` 后目录 / JSON / jar 重命名，Forge 与 Fabric 子实例 `inheritsFrom` 自动更新且界面显示“继承 1.20.1-renamed”，收藏保留；重命名后的 `1.20.1-renamed` 成功启动（日志加载 `1.20.1-renamed.jar`、`Setting user: Tester`、LWJGL 3.3.1）；删除副本移除两个目录且列表更新为 3 个实例，删除被继承的基础版本被拒绝并提示 2 个子实例；删除一个库 jar 与一个资源对象后运行校验修复，面板显示 3630 个文件、修复 2 个并恢复两文件，重命名后再次校验提示文件完整无需修复。新增 `itsl3_app_tests` 用例覆盖 ID 校验、重命名 / 复制 / 删除、子版本引用更新、副本命名递增与设置清理；截图 `29-instance-actions.png` ~ `32-file-repair.png`。
    - 未覆盖：Windows 实机目录占用 / 长路径 / 权限失败提示、大实例复制耗时与界面阻塞感；版本 JSON 本身损坏无法由修复恢复（提示重新安装）；旧版 natives 重新解压未单独构造缺失场景验证。

22. NeoForge 加载器与 PCL2 式下载详细页（2026-12-21）：
    - NeoForge：新增 `NeoForgeCatalog`（纯 Qt Core，已加单元测试）：按游戏版本区分 1.20.1 旧版 `net.neoforged:forge` 与 1.20.4+ `net.neoforged:neoforge` 的 Maven 元数据 / 安装器地址与文件命名，解析 `maven-metadata.xml` 并按游戏版本前缀选择最新版本；`DownloadSource` 增加 NeoForge Maven 镜像映射（自动模式优先 BMCLAPI，失败回退官方）；`VersionRepository` 新增 NeoForge 安装流程（取元数据 → 下载安装器 → 解包 `install_profile.json` / `version.json` → 用启动器多源队列预下载依赖库 → 调用 Java 无界面安装器 → 校验生成版本 JSON，取消/失败清理安装器与半成品），并按游戏版本自动选择 Java 17 / 21；实例识别、Mod 安装校验与整合包 `dependencies.neoforge` 接入 NeoForge，实例页 / Mod 页 / 下载页文案更新。
    - 下载详细页：`VersionRepository` 新增 `probeLoaders(game)`，并行查询 Fabric（meta.fabricmc.net）、Quilt（meta.quiltmc.org）、Forge（promotions_slim.json）、NeoForge（Maven 元数据）对指定版本的可用加载器版本并暴露 `loaderAvailability`；新增 `VersionDetailView`（下载源单选、加载器卡片列表含可用版本/暂不支持置灰、所选加载器摘要、底部取消/确认下载；未安装原版时确认后先下载原版再自动安装所选加载器）。`Backend` 新增 `openContentDetail / closeContentDetail / installContentVersion / instanceGameVersion / instanceLoader` 与 `contentDetail / contentVersions / contentDetailBusy`；新增 `ContentDetailView`（图标、标题、作者、分类、简介、下载量/更新时间/支持版本/Modrinth 来源、在 Modrinth 查看 / 复制名称、安装整合包按钮；MC 版本筛选 chips 优先展示当前实例版本，版本按 MC 版本分组并按版本号降序，默认展开当前实例对应分组，每个版本显示类型 / 加载器 / 文件大小 / 日期，可逐版本安装并标注与当前实例不兼容；NeoForge 1.20.1 兼容 Forge 模组）。
    - 实测：NeoForge 1.20.1（47.1.106）经界面安装成功，实例页识别为“MC 1.20.1 · NeoForge”，Mod 页可选并安装 AppleSkin 2.5.1（`appleskin-forge-mc1.20.1-2.5.1.jar` 写入实例 `mods/`），启动日志 `Setting user: Tester` 且 NeoForge 加载到主菜单；NeoForge 1.21.1（21.1.268）安装成功生成 `neoforge-21.1.268` 版本 JSON。版本详情页 1.20.1 探测显示 Forge 47.4.32、NeoForge 1.20.1-47.1.106、Fabric 0.20.1、Quilt 0.20.0-beta.9 可用，OptiFine 显示暂不支持；选中 Forge 后确认下载触发安装器下载并显示进度卡。Mod 详情页 AppleSkin 信息卡、筛选与分组展开正常，1.20.1 筛选下 Fabric 版本标注不兼容且按钮禁用、Forge 版本可安装并成功下载。新增 `testNeoForgeCatalog` 单元测试；截图 `33-loader-neoforge.png`、`34-neoforge-mod-target.png`、`35-version-detail.png` ~ `38-mod-detail-versions.png`。
    - 未覆盖：NeoForge 1.21.1 实例启动（已准备 Java 21 与原版 1.21.1 资源，未在沙箱进入主菜单）；OptiFine 安装未实现；快照版本详情页探测可能显示“暂不支持”；Windows 实机详情页布局与点击、加载器探测在慢网络下的等待时长。

23. 自动更新与启动器公告（2026-12-20，v0.2.1-beta）：
    - 版本号比较抽为 `itsl3::AppVersion`（纯 C++，核心库 + 单元测试）；更新清单与公告解析抽为 `UpdateFeed`（仅 Qt Core，单元测试覆盖版本校验、HTTPS 限制、SHA-256 格式、排序 / 去重 / 版本范围 / 禁用项过滤）。
    - 自动更新：`Backend` 启动时读取仓库 main 分支的 `update.json`（`raw.githubusercontent.com`，失败回退 jsDelivr），发现新版本后后台下载安装包并校验 SHA-256，右上角药丸显示“发现新版本 / 下载中 xx% / 重启安装 vX”，弹窗可立即下载、取消、跳过此版本或打开发布页；下载完成后解压覆盖程序目录并重启（Windows），程序目录不可写时改为打开发布页；设置页可关闭自动检查（每 6 小时）与自动下载。
    - 启动器公告：读取 `announcements.json`，首页实例列表上方展示最新一条（可关闭、按 ID 记录已读与隐藏），重要公告启动时弹窗；公告与更新弹窗互斥排队，不叠加；设置页“更新与公告”卡片可查看全部公告、刷新、立即检查更新。
    - 实测（Xvfb + 本地测试源 `ITSL3_FEED_BASE`）：启动后弹出公告、更新下载完成并显示“更新已准备好”；关闭公告后自动弹出更新弹窗，关闭更新后不再重复弹公告；首页公告条、设置页更新卡片显示正常。修复了公告条日期文字与徽章重叠（容器由不可见变可见时 RowLayout 不重排后加入子项，改为不用 `visible` 切换）。截图 `39-update-and-announcement-test.png` ~ `43-home-announcement-banner.png`。
    - 未覆盖：Windows 实机自动更新（重启替换 exe、程序目录不可写时的降级）、真实 GitHub 源在弱网下的表现、更新包签名校验。

24. 下载源扩展、自定义背景、Mod 管理、崩溃分析增强、下载队列与实例工具箱（2026-12-20，v0.2.2-beta）：
    - 下载源：`DownloadSource` 新增 Modrinth API（api.modrinth.com → mod.mcimirror.top/modrinth）与 CDN（cdn.modrinth.com → mod.mcimirror.top）的 MCIM 镜像映射；`Backend` 的 JSON 请求与文件下载改为多候选源（`requestJsonUrls` / `downloadFileUrls`），网络失败自动按候选顺序重试，受"下载源"设置（自动 / 直连 / 仅镜像）约束。镜像实测可达（搜索 200、CDN 302 重定向正常），并通过镜像实测重下 AppleSkin 47428 字节与原文件一致。
    - 自定义背景：`Backend::setWallpaper / clearWallpaper` 把所选图片复制到数据目录 `cache/wallpaper.*`；Main.qml 最底层绘制 Image（PreserveAspectCrop）+ 主题色遮罩（透明度可调 15%-90%），侧栏在设置背景后自动半透明（0.86），卡片保持不透明。设置页外观卡片新增"选择图片 / 清除"与遮罩滑块。实测截图 46。
    - Mod 管理：`Backend::instanceMods` 解析 jar 内 `fabric.mod.json` / `META-INF/mods.toml` / `mcmod.info` 的名称、版本、图标（图标提取到 `cache/modicons` 缓存；Forge 的 `${file.jarVersion}` 占位符从 MANIFEST.MF `Implementation-Version` 解析）；`setModEnabled`（`.disabled` 后缀改名，修复了 QFile::rename 相对路径解析到进程工作目录的缺陷）、`deleteInstanceMod`、`openInstanceModsDir`。实例页"更多"菜单新增"管理 Mod"对话框：搜索、启用禁用开关、删除、打开 Mod 目录。实测 AppleSkin 显示图标 + 版本 2.5.1+mc1.20.1，禁用 / 启用重命名正确。
    - 崩溃分析增强：`CrashDoctor` 规则从 8 条扩到 19 条（Java 版本过低 / class file version、JVM 内存分配失败、Mixin / Mod 解析与加载失败、文件权限与磁盘满、显卡 / OpenAL、网络域名与连接、正版会话与凭据、路径字符等），单规则支持多关键字别名，OOM 优先取 `Java heap space` 证据行；单元测试覆盖多规则命中与证据行选择。
    - 下载队列：新增 `QueuedContent` 队列，Mod / 光影 / 指定版本安装入口全部改为"校验 → 忙碌则入队"，`finishContentTask` 后自动开始下一个（QTimer 错峰），下载页新增"下载队列"卡片显示当前状态与排队项、支持单个移除；同时修复 NeoForge 1.20.1 实例挑选 Mod 版本时未按 Forge 47.x 兼容映射的问题（此前 NeoForge 实例装 Mod 一律报"未找到适配版本"）。实测两个 Mod 连装：第一个完成自动开始第二个。
    - 实例工具箱：`instanceWorlds / deleteWorld / instanceScreenshots / deleteScreenshot / openScreenshotFile / openInstanceSubDir（白名单子目录）/ instanceGameOptions / saveInstanceGameOptions`；实例页新增"存档 / 截图 / 配置"对话框（存档列表含大小与时间、截图缩略图网格、options.txt 八项常用配置：渲染距离 / 模拟距离 / 最大帧率 / GUI 缩放 / 难度 / 游戏模式 / 失焦暂停 / 自动跳跃；保存时未涉及键原样保留）。修复 ComboBox 声明式 currentIndex 被 model 赋值重置导致难度回显错误的问题。实测 TestWorld 显示 512 KB、截图缩略图渲染、配置读写一致（`lang:zh_cn` 等其余键保留）。
    - 未覆盖：MCIM 镜像在真实弱网下的命中率、Windows 实机的背景渲染性能、大量截图时的工具箱加载速度、整合包安装入队的整包流程实测。

25. CurseForge 免 Key 接入、内容页热门推荐与公告已读修正（2026-12-20，v0.2.3-beta）：
    - CurseForge 接入全面免 Key 化：删除官方 API（x-api-key）通道与设置页 API Key 输入，详情 / 版本列表 / 安装 / 整合包 manifest 解析统一走 cfwidget 公共接口（对未缓存项目返回 queued/processing 时自动等待重试）。下载中心搜索框可直接粘贴 CurseForge 项目链接 / slug / 数字 ID（`extractCfProjectRef`），解析出项目卡片（带 CurseForge 徽章）后进入与 Modrinth 相同的详情、版本选择与安装入队流程；整合包支持 CurseForge manifest zip（自动解压、识别游戏版本与加载器、overrides 落盘、文件按 forgecdn 构造地址下载）。cfwidget 的 `downloads` 为 `{monthly,total}` 对象，统一取 `total` 修复下载量显示为 0 的问题。文件直链按 `files/<id/1000>/<id%1000>/<filename>` 构造，实测 AppleSkin 经 mediafilez.forgecdn.net 下载 SHA-1 与元数据一致。
    - 内容页热门推荐：打开"模组 / 光影 / 整合包"标签页即自动执行空关键词搜索（`onActiveChanged → refreshIfNeeded`），Modrinth 空查询按下载量降序返回热门项目，页面不再空白等待；加载中显示"正在加载热门内容…"。实测 Mod 标签自动列出 Fabric API（3.0 亿）/ Sodium（2.7 亿）/ Iris 等热门项。
    - 公告已读修正验证：弹窗关闭（含 Esc）时 `markAnnouncementsSeen` 写入 settings.ini，启动与公告刷新仅在有未读新公告 ID 时弹窗（`hasUnreadAnnouncements`）。端到端实测：清空已读 → 启动弹窗 → 关闭后 settings.ini 写入全部公告 ID → 再次启动不再弹窗（首页公告条仍展示）。修复 `m_cfThrottle` 随官方 API 通道一并移除。
    - 未覆盖：cfwidget 免 Key 无前置依赖关系（官方 API 才提供 relations），CurseForge Mod 安装不自动装前置；Windows 实机验收与 CurseForge 整合包完整安装实测未做。

26. 版本绑定启动账户、Java 文件选择与导出整合包（2026-12-20，v0.2.4-beta）：
    - 版本绑定启动账户：实例设置新增"启动账户"下拉（跟随主界面账户 / 各账号），保存到 `instances/<id>/instance.ini` 的 `launch/accountId`；`launch()` 启动时优先使用绑定账户（账户被删除时回退主界面当前账户），同一版本下次启动不再切换账号，微软账号的令牌续期同样按绑定账户执行。
    - 设置页 Java 文件选择：Java 运行时卡片新增"浏览…"按钮，弹出系统文件对话框选择 java.exe / javaw.exe（含 `*.exe *.bat *.cmd` 过滤与"所有文件"兜底），选中后写入全局 Java 路径；实例设置弹窗的 Java 路径行同步加了"浏览…"按钮。
    - 导出整合包（PCL2 式）：实例页"更多"菜单新增"导出整合包"对话框——整合包名称 / 版本号 / 引用内容列表（游戏本体设置、启用的 Mod、已禁用 Mod、配置、地图、资源包、光影包、服务器信息，各项显示文件数与体积，地图与已禁用 Mod 默认不勾选）/ 导出位置（系统文件夹对话框，默认数据目录下"导出"文件夹）。按 MCBBS 整合包标准打包：`mcbbs.packmeta`（`formatVersion 1` + `addons` 写入 MC 版本与 Fabric / Quilt / Forge / NeoForge 加载器版本，加载器版本从版本 JSON 的库列表或版本 ID 解析）+ `overrides/`（勾选内容原样复制，禁用 Mod 保留 `.disabled` 后缀），导出产物 PCL2 / HMCL 可直接导入。压缩基于 miniz 新增 `ZipArchive::compressDirectory`（相对路径条目、失败清理半成品），复制与压缩在 `QThreadPool` 后台线程执行避免 UI 卡顿，完成后通知导出路径；重名导出自动追加时间戳。
    - 实测：ctest 全绿（新增 `compressDirectory` 往返回归）；独立 Qt 测试程序端到端验证——`exportPackItems` 各项计数正确、`saveInstanceConfig` 写入 `accountId=acct-b`、导出的 `DemoPack-1.0.0.zip` 含 `mcbbs.packmeta`（addons：minecraft 1.20.1 + fabric 0.16.9，从 `net.fabricmc:fabric-loader:0.16.9` 正确提取）与全部勾选的 overrides 内容；Xvfb 界面实测实例设置弹窗显示账户下拉并可保存选择 Bob（ini 落盘验证），"…"菜单出现"导出整合包"入口。
    - 未覆盖：导出整合包在 PCL2 / HMCL 的实际导入验证；Forge / NeoForge / Quilt 实例的导出实测（加载器版本解析逻辑覆盖，未逐一实测）；Windows 实机的原生文件 / 文件夹对话框行为；导出对话框的 FolderDialog 在 Windows 的表现。

27. 下载失败诊断、实例备份、导入已有游戏与更新包签名（2026-12-20，v0.2.5-beta）：
    - 下载失败诊断与恢复：新增 `DownloadDiagnosis.h`——把下载失败分为网络错误（按 QNetworkReply 错误码细分 DNS 解析失败 / 连接超时 / 连接被中断 / 404 / 拒绝访问 / 代理错误等）、磁盘写入错误（经 errno 细分磁盘空间不足 ENOSPC / 无写入权限 / 文件被占用）、目标文件被占用、SHA-1 校验失败四类并生成可行动的中文提示；`VersionRepository` 下载链路全面检查写入结果（单线程与分片下载的 `readyRead` 均检查 `write()` 返回值，写入失败立即中止并按类别报错，分片与单线程落盘统一走 `commitPart`），单线程 finished 时先写完 reply 缓冲尾包再关文件（修复潜在截断）；**被占用的目标文件安全重试**：`commitPart` 在 `remove` / `rename` 失败且 errno 为 EACCES / EPERM / EBUSY / EEXIST 时保留已通过校验的 `.itsl3-part`，2/4/6 秒延迟自动重试替换 3 次，仍失败则报"文件正被其他程序占用（可能是杀毒软件、资源管理器或游戏进程）"并保留下载内容（重试无需重新下载）；重试与最终失败的状态消息带上分类原因。`GameRepair` 同步接入：下载失败原因分类、`commitRepaired` 占用延迟重试、修复落盘不再整轮作废。
    - 实例备份与恢复：实例"更多"菜单新增"备份与恢复"对话框——`createInstanceBackup` 后台线程打包 saves / config / mods / options.txt / servers.dat 到 `<dataRoot>/backups/<实例>/<名称-时间戳>.zip`（内嵌 `backup.json` 元数据：实例 / MC 版本 / 加载器 / 时间 / 各目录文件数），列表显示历史备份（时间 / 体积）支持恢复与删除；`restoreInstanceBackup` 先自动生成"恢复前安全备份"防误覆盖，再替换备份中包含的内容目录（替换前清空对应目录），zip 可拷到其他电脑在 itsl3 中恢复实现迁移。备份对话框弹出系统文件夹选择的恢复走同一线程池。
    - 导入已有游戏实例：实例页新增"导入已有游戏"按钮——`scanExternalGames(gameRoot)` 扫描官方启动器 / PCL / HMCL 等的 `.minecraft` 目录（`versions/*/` 下含同名 JSON 的目录），解析版本 ID、继承版本（inheritsFrom）与加载器类型（从库名 / mainClass 识别 Fabric / Forge / NeoForge / Quilt / vanilla），探测存档与 Mod 位置（版本隔离目录优先，否则共享目录）；对话框列出发现的所有版本（可单选，显示存档 / Mod 来源），`importExternalGame` 拷贝版本 JSON / jar 及 inheritsFrom 父版本链（本地已有即止）、创建实例目录并导入 saves / config / mods / resourcepacks / shaderpacks / options.txt / servers.dat，同名版本冲突时提示先重命名。
    - 更新包签名校验：引入 TweetNaCl（公有领域单文件 Ed25519），新增 `itsl3::verifyEd25519` 与发布者公钥常量（内置客户端）；`update.json` 新增 `signature` 字段（更新包的 base64 detached 签名），自动更新在 SHA-256 校验通过后再验 Ed25519 签名，签名存在但无效时拒绝安装并删除下载文件（防篡改 / 防冒充更新源）；签名字段缺失时保持向后兼容。签名私钥仅项目所有者持有，不入仓库。
    - 实测：ctest 全绿（新增 Ed25519 有效签名 / 篡改内容拒绝 / 篡改签名拒绝三组回归，测试向量由 RFC 8032 固定私钥生成）；独立 Qt 测试程序 15/15 通过——备份 zip 创建、误删存档 + 加新 Mod 后恢复（存档还原、内容一致、恢复替换 mods 目录、恢复前安全备份生成）、扫描外部目录发现 2 个版本、demo-ext 识别为 fabric、导入成功（版本文件 / 父版本 1.20.1 / 共共享存档 / 共享 Mod 全部落位）；期间发现并修复 backup.json 未 close 即压缩导致的元数据损坏。端到端"启动前完整性检查"在真实 1.21 安装上验证：删除 7 个全景图资源后启动，自动修复 7 个文件并继续启动。
    - 未覆盖：Windows 实机的文件占用（杀毒软件 / 游戏进程锁定）触发路径、备份大实例耗时、导入对话框在 Windows 的 FolderDialog 行为；迁移到另一台电脑的实机验证。

28. 导入已有游戏修复：外层目录自动定位 + Windows 路径归一化（2026-12-20，v0.2.6-beta）：
    - 用户反馈：选择 PCL2 整合包外层目录（如 `D:\我的世界pcl2盗版`，游戏实际在其下的 `.minecraft\versions\`）时提示"该目录下没有找到 versions/ 里的版本"。根因两个：`scanExternalGames` 只检查所选目录下直接的 `versions/`，不会往下一层找 `.minecraft`；且 Windows FolderDialog 返回的 `file:///D:/...` URL 在 QML 端被 `slice(7)` 简单处理成 `/D:/...`（多余前导斜杠）且中文路径未经 percent-decode，QDir 解析失败直接按"目录不存在"返回空。
    - 修复：C++ 端新增 `normalizeLocalPath`（QUrl 解码 file:// URL、正斜杠统一、剥离 Windows 盘符前的多余 `/`）与 `resolveGameRoot`（依次尝试所选目录本身 → `.minecraft` → `minecraft` → 一级子目录及其 `.minecraft`，返回含 `versions/` 的真实游戏根目录）；`scanExternalGames` 每个结果附带 `root` 字段（实际定位到的游戏根目录），QML 选中版本时同步记录 `selectedRoot`，`importExternalGame` 改用该 root 定位共享 saves / mods / 配置；父版本链改用所选版本自身所在的 versions 目录解析（不再依赖用户选择的根）；空结果提示文案说明已自动查找的范围。
    - 实测：bktest 新增用例全通过——外层目录 + `.minecraft` 嵌套结构自动发现（含父版本共 2 条）、root 正确指向 `.minecraft`、从外层目录导入成功且版本隔离存档落位、`file://` URL 与 percent-encoded 中文 URL 两种形式均接受；Xvfb 冒烟无新增 QML 错误。


29. 导入已有游戏引用模式：直接使用原目录不复制（2026-12-20，v0.2.7-beta）：
    - 用户反馈：导入会复制整个游戏目录，对几 GB 的整合包又慢又占空间，希望像 PCL2"添加已有文件夹"一样直接把原目录当游戏目录用。
    - 实现：`importExternalGame` 新增 link 模式（默认 true，QML 导入对话框三选一：直接使用原目录 / 复制到 itsl3）——仅拷贝版本 JSON / jar 与 inheritsFrom 父版本链（KB 级，复用既有启动计划与继承链解析），不建实例内容目录；ini 写 `external/runDir`（版本目录已隔离出 saves/mods 则用版本目录，否则用游戏根目录）与 `external/versionSource`。
    - 运行目录统一：新增 `instanceRunDir`（外部实例返回原目录）并接入启动器（`game_directory` 变量与进程工作目录）、Mod 管理、存档 / 世界管理、截图、options.txt 读写、导出整合包、备份与恢复——外部实例的这些功能直接作用于用户原文件夹；`Q_INVOKABLE instanceDir` 同步返回运行目录（截图缩略图等 UI 正确）。`isExternalInstance` / `externalRunDir` 供 QML 使用；实例列表新增 `external` 字段，卡片显示"原目录引用"徽标（Badge 新增 teal tone）。
    - 安全边界：外部引用实例跳过启动前文件完整性检查（不自动改动其他启动器管理的目录）；删除外部实例仅删除 versions/<id> 登记与 ini（InstanceFiles::removeInstance 只动 dataRoot），原文件夹不受影响，删除对话框针对性文案说明。
    - 实测：bktest 全通过——link 导入成功、runDir 指向原目录、数据目录无内容拷入、Mod 列表来自原目录、删除后原目录完好；UI 冒烟无新增 QML 错误。GameLauncher 工作目录切换逻辑经代码走查（启动端到端未在沙箱实测）。
30. 体验优化：下载设置预设、统一任务中心、实例操作重排与可操作错误提示（2026-12-20，v0.2.8-beta）：
    - 下载设置预设化：设置页"下载并发文件数 / 单文件分片数"两个数值框改为"自动（6/4）/ 稳定（2/1，单线程最稳）/ 高速（12/6）"三档预设按钮，数值选项折叠进"高级设置…"（改数值自动视为自定义并提示可恢复自动），预设按 download/parallelFiles+shardCount 组合反推。
    - 统一任务中心：Backend 新增 `tasksCenter` Q_PROPERTY（300ms 节流合并刷新信号）——聚合版本/内容安装（repository busy/status/progress/speed、暂停态）、整合包多阶段安装（contentStatus）、文件校验修复（repair running/status/report target）、备份与恢复（backupRunning）、Java 运行时下载（progress/status）、启动器更新下载（progress）；失败任务以 `m_lastFailedKind/Message` 保留（成功完成对应任务时清除）。左侧导航新增"任务中心"入口（运行中任务数显示在标题），新增 TasksPage.qml：任务卡（状态徽标 / 进度条 / 详情 / 失败原因）+ 失败任务"重试"与"打开日志"按钮 + 运行任务"去处理"跳转对应页面（下载 / 实例 / 设置）。
    - 可操作错误提示：Backend 新增 `actionNotice(message, error, actions)` 信号与 `runNoticeAction`（openLogs=打开日志目录 / retry=按 m_lastFailedKind 分派到 retryLastInstall / repair.start / createInstanceBackup）；接入安装失败（VersionRepository 记录 m_lastInstallKind/参数新增 retryLastInstall）、启动失败、手动修复失败（与启动前自动检查通过 m_fileCheckPending 区分）、备份与恢复失败；Main.qml toast 重构为可带按钮的两行布局，错误通知显示 8–10 秒（普通 4.2 秒）。
    - 实例操作重排：卡片新增"Mod"快捷按钮（管理 Mod 前置），"选择"改为"设为启动目标"（已选中时不显示按钮），徽标行新增"启动目标"Badge（accent tone）标明当前启动实例；"更多"菜单保留低频与危险操作（重命名 / 复制 / 导出 / 备份 / 修复 / 删除）。
    - 实测：ctest 回归全绿；bktest 30 项全通过；offscreen 冒烟无新增 QML 错误（仅既有 palette 警告）；任务中心空态 / 聚合逻辑经代码走查，真实下载任务显示待实机验收。
31. 联机模块：陶瓦联机（Terracotta）核心自动下载并启动（2026-12-21，v0.2.9-beta）：
    - 需求：新增「联机」——集成陶瓦联机，点击一次自动下载核心并启动。
    - 核心（`itsl3::TarGzArchive`，include/itsl3/TarGzArchive.h + src/core/TarGzArchive.cpp）：基于内置 miniz 的 .tar.gz 解压——跳过 gzip 头后 raw inflate，解析 ustar/GNU tar（支持 prefix、GNU longname、pax 跳过、八进制与 base-256 数字字段、可执行位），拒绝绝对路径 / 盘符 / ".." 越界条目（整包拒绝并报错），不依赖系统 tar/gzip。
    - `TerracottaManager`（src/app/TerracottaManager.h/.cpp，Backend 暴露 `terracotta` 属性）：`ensureAndStart()` 一键流程——检测本地核心（`dataRoot/tools/terracotta/<version>/terracotta[.exe]`）→ 缺失时请求 GitHub latest API（8s 超时，失败回退固定版本 0.4.2）确定版本与资产 → 下载 `terracotta-<ver>-<platform>-pkg.tar.gz`（GitHub 资产 → GitHub 直链 → CNB 镜像 → Gitee 镜像逐个尝试，校验 HTTP 200 + gzip 魔数 + 体积，`DownloadDiagnosis` 生成失败原因）→ TarGzArchive 解压 → 规范化可执行文件名并设可执行位 → 以 `--hmcl <portFile>` 集成模式启动核心 → 轮询端口文件 → 读取端口并开始 500ms 轮询 `/state`（按 index 单调忽略过期响应）。
    - 控制接口：`hostRoom()` → `/state/scanning?room&player`（房主扫描本机局域网端口）；`joinRoom()` → `/state/guesting?room&player`；`leaveRoom()` → `/state/ide`；`stop()` → `/panic?peaceful=true`（超时强杀）；`fetchMeta()` → `/meta`；`fetchLog()` → `/log?fetch=true`，核心未运行时回退读取控制台日志与 `%TEMP%/terracotta/<最新>/application.log`。
    - 健壮性：已有其他实例（如 HMCL 启动的陶瓦核心）占用全局锁时，新进程会作为附属进程写出端口后以 0 退出——`onProcessFinished` 检测到该情况直接接入已有实例（`m_attached`），`stop()` 对附属实例只断开管理、不结束对方进程；核心意外退出给出退出码并触发可操作错误通知（重试 = 重新 ensureAndStart，打开日志文件夹）。
    - 界面（qml/pages/MultiplayerPage.qml）：顶部核心卡片（状态徽标：核心未下载 / 准备中 / 核心已就绪 / 运行中；下载进度条；「下载核心并启动」「启动联机核心」「停止核心」按钮；作者与 AGPL-3.0 署名、项目主页链接）；运行中按状态切换卡片——待机（显示名 + 创建房间 / 输入房间码加入）、房主扫描中、创建中、房间已就绪（大号房间码 + 复制 + 成员列表）、加入中（NAT 难度）、已加入（大厅提示 + 备用直连地址 + 成员列表）、异常（按 type 0–5 给出原因 + 返回重试 / 查看日志）；底部运行日志卡片（查看/收起/刷新/打开核心文件夹，等宽只读文本）。
    - 与现有体系集成：左侧「游戏」分组新增「联机」入口（pageIndex 8，页面标题/副标题同步）；Backend 将核心下载注册进任务中心（gotoPage=multiplayer），失败记录保留并支持任务中心重试；错误通过 `emitErrorWithActions(kind=terracotta)` 走可操作通知（重试 / 打开日志）。
    - 实测：ctest 全绿（新增 TarGzArchive 夹具回归：三文件解压、嵌套内容、可执行位、越界条目拒绝、isSafeEntryName）；独立端到端测试 tctest（15 项全通过）——干净目录自动下载 v0.4.2 → 解压出可执行核心 → 启动并取到 meta → hostRoom 进入 host-scanning → leaveRoom 回 waiting → joinRoom 进入 guest-starting → 再次 leaveRoom → 拉取日志 → stop 后进程退出 → 二次启动 0.4 秒内完成不重复下载；Xvfb + xdotool 实测界面：点击「下载核心并启动」完成下载并显示运行中、创建房间显示扫描卡片、输入房间码加入显示建立通道卡片、无效房间转入异常卡片并自动展开日志、停止核心后核心进程退出；离线构建与便携包启动正常。
    - 未在沙箱验证：Windows 实机上的核心下载与启动（Windows 包内含 VCRUNTIME140.DLL，随包解压到同目录）、与好友真实跨网络联机的端到端（需两台机器 + 真实存档开放局域网）、macOS 未打包。

32. 无边框窗口与玻璃碎裂关闭动画、实例文件夹与 PCL2 图标（2026-12-23，v0.3.0）：
    - 移除原生标题栏，自绘三键、拖动、双击最大化与四边四角缩放；关闭时播放放射裂纹与碎片飞散动画（`GlassShatter.qml`）。
    - 实例管理左侧新增「文件夹」栏按版本目录/外部目录分组；`GameIcon` 按 PCL2 规则匹配方块图标（整合包 `PCL/Logo.png`、快照命令方块、远古圆石、Forge 铁砧、Fabric 布料、NeoForge、OptiFine 草径等），支持自定义图标并读写 `PCL/Setup.ini` 的 `Logo` / `LogoCustom` 与 PCL2 互通。
33. QML 插件系统 Phase 2、CurseForge 搜索与中文词条（2026-12-25，v0.4.0）：
    - `.itslpack`（ZIP）安装包安全校验（越界、符号链接、解压体积、`minAppVersion`），`PluginManager` + `PluginHostApi` + `PluginView`（独立 `QQmlContext`，`backend` 置空，仅暴露 `host` / `pluginInfo` / `appTheme`）；安装权限弹窗、官方源 SHA-256 + Ed25519 签名、未签名本地包提示、加载失败熔断卡片；启用插件挂载到 `plugin:<id>` 页面并显示在侧边栏「扩展插件」分组。
    - 下载中心 Mod 搜索支持 Modrinth / CurseForge 源切换；CurseForge 模组递归安装必需前置依赖、支持 CF 整合包安装与一键安装适配当前实例版本；内置 PCL2 中文词条映射（约 1.18 万条）支持中文名搜索；MCIM 镜像与 cfwidget 兜底。
    - 启动钩子底层接口 `ILaunchHook` / `LaunchHookRegistry` 建立。
34. 对标 PCL 的启动与实例管理大修、Mod 更新与整合包闭环（2026-12-25，v0.5.0）：
    - 游戏改由托管 `QProcess` 启动，日志实时写入 `logs/<实例>-<时间>.log`；关闭启动器不杀游戏；实例列表/首页显示「运行中」并可一键终止；异常退出自动收集日志尾部与 `crash-reports/*.txt` 弹崩溃诊断窗（摘要、建议、打开日志、一键校验修复、转诊断页）。
    - Java 主版本上下限区间计算与匹配、支持 `downloadFeature` 自动下载 Java 8/11/16/17/21；拦截低于下限/高于上限的显式 Java；32 位 Java 配 >3072MB 内存拦截与可用物理内存提醒。
    - 全局与实例双层 JVM/游戏参数、GC 模式（自动/G1/ZGC）、`log4j2` 参数、自动进服（`--server` / Quick Play）、离线皮肤与披风、启动前后命令（前命令失败中止）、启动最小化、Windows 独显优先；支持预览启动命令与导出 `.bat` / `.sh` 脚本；版本隔离可开关（natives 始终按实例隔离）；路径含 `!` / `;` 预警。
    - Mod 元数据覆盖 Fabric / Quilt / NeoForge / Forge（含 `mcmod.info`）与图标缓存、后台异步扫描；Modrinth 按 SHA-1 检查更新与一键更新全部（多源下载与哈希失败换源）；多选批量启用/禁用/删除、按钮导入与拖拽 `.jar` 安装。
    - 整合包导出默认标准 Modrinth `.mrpack`（附 sha1/sha512 索引，反查不到的 Mod 打入 `overrides/mods/`），也可选 MCBBS zip；本地导入支持 Modrinth `.mrpack`、CurseForge zip、HMCL、MultiMC、MCBBS 五种格式（后台解压）。
35. 插件系统 Phase 3：启动钩子桥接、10 项宿主权限与官方签名插件（2026-12-25，v0.5.1）：
    - `LaunchHookRegistry` 增加互斥锁、同 id 覆盖、`removeHook` / `hasHook`，接入 `GameLauncher::buildCommand`（真实启动、命令预览与脚本导出共用）；`CallbackLaunchHook` 桥接 QML JS 回调（经 `QJSEngine` 构造 `ctx` 并调用，跨线程用 `Qt::BlockingQueuedConnection` 切回宿主线程）。
    - 钩子 `ctx` 含 `versionId / gameVersion / instanceDir / javaPath / account`（`account` 白名单 `id/name/type/uuid`，不含 token）；返回 `jvmArgs`（插入 `mainClass` 前）、`gameArgs`、`environment`、`cancelled` + `cancelReason`；JS 异常只通知不阻断启动；禁用/卸载/覆盖安装立即移除钩子，启用插件常驻生效。
    - `PluginPackage` 权限目录扩至 10 项；`PluginHostApi` 新增 `isInstanceRunning / terminateInstance / openInstanceFolder / openInstanceSubDir / getMods / setModEnabled / openModsFolder / getAccounts / selectAccount / registerLaunchHook / unregisterLaunchHook / hasLaunchHook`；`PluginHostApi` 析构自动注销钩子。
    - 官方源上架 `quick-launch`（快捷启动面板，7 项权限）与 `jvm-tuner`（JVM 参数调优助手，`launch.hook`），版本均为 1.0.1 并使用带版本号文件名避免 Raw CDN 缓存旧包。
## 下一迭代优先级（面向 v0.5.2+）

1. Windows 实机回归验收 v0.5.0 / v0.5.1 新增能力：托管游戏进程的日志落盘与崩溃弹窗、Java 区间校验与运行时下载、高级启动参数与脚本导出、`.mrpack` 导出与五种本地整合包导入、官方插件源一键安装与启动钩子注入（Windows 下命令行与环境变量生效）。
2. 插件系统下一阶段：官方插件数量扩充；在权限模型允许的前提下评估开放内容下载/安装类宿主接口（Mod 安装入队、整合包安装跳转）；评估插件挂件嵌入宿主页面、Sidecar 独立后台进程插件与更严格的 QML 隔离。
3. Windows 实机验收陶瓦联机（核心下载、`VCRUNTIME140.DLL` 同目录加载、跨网络房间联机）与两台设备端到端联调。
4. NeoForge 1.21.1 实例启动实测、旧版 Forge（1.16.5 及更早）与 Quilt 启动实测；NeoForge 在线整合包与 `.mrpack` 在线整包安装全链路实测。
5. 光影安装后的 Iris / OptiFine 前置提示与联动安装；OptiFine 版本下载安装选项目前仍显示「暂不支持」。
6. 远古版本（1.6 以前）资源迁移与 LWJGL 2 实机启动验证；首页资讯流；其他皮肤站外置登录实测与 authlib-injector.jar 内置或自动下载。
7. 微软正版账号真实浏览器设备码授权 + Windows DPAPI 令牌加密与续期的实机端到端验收。

## 已知限制

- **插件边界（0.5.1）**：QML 插件与启动器同进程运行，并非严格安全沙箱（本地导入包标记「未签名」，应只安装可信来源包）；插件不能通过 `host` 直接在线下载/安装 Mod 或整合包、安装游戏版本或触发文件修复（可跳转内置页面或 `openUrl`）；不能往启动器现有页面内部嵌入插件挂件；暂无 Sidecar 独立进程插件。插件加载/运行失败依赖熔断卡片恢复；钩子 JS 抛错只发通知并跳过。
- **加载器与版本**：Mod 在线安装要求目标实例为 Fabric / Quilt / Forge / NeoForge 实例（原版实例需先装加载器）；NeoForge 1.20.1 兼容 Forge 模组，其余按 Modrinth 的 neoforge 标签匹配。光影安装到 `shaderpacks` 后仍需 Iris 或 OptiFine 才能生效。Forge / NeoForge 官方安装器不支持暂停、只可取消。1.20.1 原版 / Fabric 0.20.1 / Forge 47.4.32 与 NeoForge 1.20.1 已在 Linux 实测安装或进入主菜单，但不同 Forge / NeoForge 版本组合与 Windows 实机覆盖有限。
- **CurseForge 免 Key 通道**：经 cfwidget 等公共接口解析，稳定性受第三方服务可用性与限流影响；中文词条搜索基于本地映射表，未收录词条仍需英文关键词。
- **Modrinth / 网络**：Modrinth CDN 在部分网络下速度较慢，已支持 MCIM 镜像回退与多源重试，但大整合包下载耗时仍取决于网络环境。`.mrpack` 导出对 Modrinth 反查不到的网络 Mod 采用 `overrides/mods/` 打包保底（包体积更大但可自包含安装）。
- **数据目录与实例操作**：版本重命名 / 复制 / 删除为同步文件操作，复制大整合包实例会短暂阻塞界面；Windows 下目录被游戏或资源管理器占用会失败并提示原因。文件修复只覆盖客户端 jar、库、natives、资源索引与资源对象，版本 JSON 损坏需重新安装。外部引用实例跳过启动前完整性检查，删除外部实例不删用户原目录。
- **账号与平台**：非 Windows 平台无 DPAPI，令牌回退加密仅为开发方案；目标平台为 Windows，Linux x86_64 便携包为附带产物。微软正版登录设备码链路、DPAPI 持久化与 Windows 自动更新覆盖重启仍建议在真实 Windows 环境验收。
