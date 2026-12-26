# 验证记录

## v1.1.0 验证（2026-12-26）

- 应用图标：
  - 根因：仓库此前无任何 `.ico`/`.rc` 或 `windowIcon` 设置，Windows 任务栏与窗口左上角显示系统默认空白图标。
  - 排坑：按 `BrandMark` 路径渲染图标后，在 Xvfb/xcb 下发现 `_NET_WM_ICON` 属性存在但像素数组为空——Qt `QXcbWindow::setWindowIcon` 生成的 `2+256*256=65538` 个 CARDINAL 超过 X11 默认单请求上限 65536。改为 `QIcon::addFile` 组装 16/24/32/48/64/128 六档多尺寸图标后，实测 `_NET_WM_ICON` 成功写入（长度约 17016 字符）。
  - Windows 端：`resources/itsl3.rc` 嵌入多尺寸 `icon.ico`，交叉编译后 `objdump -h` 确认 `.rsrc` 段约 34KB 非空；`main.cpp` 启动与 `objectCreated` 均设置多尺寸 `QIcon`。
- 插件 API 与自动热重载测试（`PluginV1Tests` 第 7 节新增断言）：
  - `ctx.commands.register` 返回 disposer、命令执行返回正确结果（20+22=42）、disposer 注销后列表清空；同名命令在旧实例热重载后自动注销不冲突。
  - `ctx.clipboard` 写入/读取正常（测试宿主切为 `QGuiApplication` + `QT_QPA_PLATFORM=offscreen`，并为 Scope 加非 GUI 环境空指针保护）。测试插件脚本须以 `apply(ctx)` 导出。
  - `QFileSystemWatcher` 排坑：仅监听目录不会收到目录内**文件内容修改**事件（Qt 目录 watch 只报子项增删/重命名），补充逐文件 watch 后修改 `main.js` 450ms 防抖自动触发重载，JS 上下文指针变更且命令输出由 `v1` 变为 `v2`；关闭自动热重载后改文件不触发（仍为 `v2`），手动 `reloadPlugin` 后变 `v3`；卸载插件后命令从全局中枢移除；开关状态跨实例持久化。
- 本机 Release `ctest` 8/8 全部通过；`qmllint` 无真实 Error（Qt 6.4 `ApplicationWindow` 无 QML `icon` 属性，已移除，统一走 C++ `window->setIcon`）。
- Xvfb + xdotool 实机验证：`Ctrl+K` 打开命令面板（右上角 `×` 正常）、输入 `nav:plugins` 回车跳转「插件管理」、自动热重载开关卡片正常显示为开启、点击面板 `×` 后窗口像素级恢复至无弹窗状态。

## v1.0.3 验证（2026-12-26）

- 用户请求实进房间 `U/YY31-06DH-RWG5-ABBV`（房主 hg，核心 v0.4.2）：
  - 沙箱内直接跑官方 v0.4.2 Linux 核心加入，日志报默认节点 `public.easytier.cn`/`public.easytier.top` DNS `no records found`（1.1.1.1 公共 DNS 亦返回 NXDOMAIN），`etnode.zkitefly.eu.org` 返回 HTTP 200 HTML 而非节点重定向，`exception PingHostFail`。
  - 通过 `public_nodes` 传可用社区节点 `udp://boi.de5.net:11010`（以及 `udp://225284.xyz:11010`、`udp://161.33.207.13:51010`）实测成功连上公共服务器（`new peer connection added`），但 `[RoomExperiment]: Cannot find scaffolding server` 后 `PingHostFail`，并在网络内未见任何 `scaffolding-mc-server-*` 房主节点——证明房主端 EasyTier 同样未接入公共网络。
  - 另确认当前沙箱对非白名单 TCP 端口代答 SYN-ACK 后丢弃非 HTTP 流量（UDP 不受影响），为环境网络限制而非核心缺陷。
- 代码修改：`TerracottaManager::hostRoom/joinRoom` 增加可选 `publicNode`（拒绝含空白的多个地址拼写）并透传 `public_nodes`；`MultiplayerPage.qml` 新增公共节点输入框并持久化到 `terracotta/publicNode`；顺手修复 `loadPlayerName` 中 JS 字符串误调 `.trimmed()` 的问题。
- 本机 Release 构建 `ctest` 8/8 通过，`qmllint` 无 Error；MinGW 交叉编译 `itsl3.exe` 通过（UA 为 `itsl3/1.0.3`）。

## v1.0.2 验证（2026-12-26）

- 根因复现与定位：用户启动 1.21 日志报 `VM option 'G1NewSizePercent' is experimental and must be enabled via -XX:+UnlockExperimentalVMOptions` 与 `The unlock option must precede 'G1NewSizePercent'`。核对源码确认 `LaunchCommandBuilder.cpp`（内置 G1 分支）与 `examples/plugins/jvm-tuner/main.js`（`useG1Preset`）均未在 `G1NewSizePercent` 前注入解锁参数；而实例自定义 JVM 参数与 `jvm-tuner.customJvm` 均拼接在预设之后，用户在自定义框补加解锁参数会因顺序靠后再次报错。
- 修复与测试：
  - 内置 G1 分支在 `G1NewSizePercent`/`G1ReservePercent` 前插入 `-XX:+UnlockExperimentalVMOptions`（Java 24 `UseCompactObjectHeaders` 同样前置）；`jvm-tuner` 2.0.2 在 `useG1Preset` 首段注入解锁参数并重新签名打包上架 `plugins.json`。
  - `LaunchModTests` 断言解锁参数索引早于 `G1NewSizePercent`；`PluginV1Tests` 对真实加载的 `jvm-tuner` 执行 `localHooks.runAll` 断言钩子输出的解锁顺序。
  - 本机 Release 构建 `ctest` 8/8 全部通过；MinGW 交叉编译 `itsl3.exe` 通过（字符串核对含 `1.0.2` 与 `itsl3/1.0.2` UA），Windows/Linux 双平台压缩包重新生成。

## v1.0.1 验证（2026-12-26）

- `ctest --output-on-failure` 8/8 通过；`PluginV1Tests` 新增断言「覆盖安装插件包后旧 JS 运行时被销毁并以新实例重建」（验证 `contextApiForPlugin` 指针变更）。
- `qmllint` 检查全部改动的 10 个 QML 文件无 Error；脚本静态核验 21 个含 `×` 按钮的弹窗外层标题行均具备 `Layout.fillWidth: true` 与弹性占位。
- Xvfb 实机（`xdotool` 真实点击 + 截图）验证：
  - 首页顶栏不再显示「AI 已开」胶囊，左下角版本为 `v1.0.1`；
  - 市场详情弹窗：右上 `×` 点击后关闭，底部「关闭」按钮可见；
  - 插件源管理弹窗：右上 `×`、底部「完成」点击均关闭，点击弹窗外遮罩也关闭；
  - 安装预览弹窗：右上 `×` 取消后批量队列状态正确复位，随后再次下载安装成功；
  - 插件设置弹窗与卸载确认弹窗：右上 `×` 点击均正确关闭且不执行破坏性操作；
  - 设置页 AI 区块文案明确标注「启动器本身不内置 AI 助手」；全程应用日志无 QML Warning / ReferenceError。
- Windows MinGW 交叉编译通过；双平台 1.0.1 压缩包结构与权限校验通过。

## v1.0.0 验证（2026-12-25）

- **构建与单元测试**：Linux GCC（Qt 6.4.2）与 Windows MinGW 交叉编译 Release 均通过；`ctest --output-on-failure` **8/8 全部通过**。
- **新增插件专项测试 `PluginV1Tests`（集成在 `itsl3_plugin_tests` 内）**覆盖：
  - DSH 服务栈叠放与回退（提供者 B 生效、注销后回退 A 且 consumer 不中断）、`ctx.inject` 声明依赖与嵌套 `inject` 的就绪启动、单独内层依赖消失仅回收内层组、外层依赖消失整组回收与恢复后重注入、`ctx.math` Proxy 与 `ctx.get` 动态路由；
  - `waterfall`（5→18）、`bail`（跳过 null 取首个有效值）、`once`、`parallel`、`ctx.on` 返回取消函数、`setTimeout`/`setInterval`/`clearInterval`；
  - 声明式 `registerPage`（`render` 函数经 QVariantMap 传递与调用）、`overridePage` 接管 `home` 与内置 `plugins` 页拒绝接管、`restoreAllOverrides` 一键恢复、停用后页面自动注销；
  - `ctx.server` 真实网络端到端：默认随机端口+令牌、未带 token 401、带 token JSON 响应与 `Set-Cookie` 下发、`setTimeout` 异步 `respond` 201 返回、静态 `index.html` 兜底；原生 `QTcpSocket` RFC 6455 握手（`Sec-WebSocket-Accept` 校验）+ 掩码帧解码与 `send` 回显；
  - `ctx.processes.exec` Shell 输出与 `timeoutMs` 超时终止；无 `files.fullAccess` 越界写沙箱外路径被拒绝、有权限可写；`developerMode` 开/关实时切换运行时权限并正确回写 `jsRunning`；
  - 插件市场：本地回环 `PluginHttpServer` 模拟多源（含 `addSource` 忙时自动补刷新、内置源启停开关）验证聚合、分类/精选/兼容性/高危权限详情富化、内联 README 拉取、一键下载 + SHA-256 校验 + 全局预览确认安装闭环、配置公钥源坏签名 `signatureInvalid` 拒绝安装；
  - 仓库自带 `examples/plugins/easy-server` 与 `jvm-tuner` 源码直接 `loadInstalledManifest` + `PluginRuntime` 启动冒烟与视图树非空验证。
- **GUI 端到端（Xvfb + xdotool 实机点击与截图）**：
  - 插件市场页渲染（分类胶囊、精选角标、搜索/排序/源弹窗）、源管理开关 UI、详情弹窗 Markdown 内联渲染与权限风险页签（普通/敏感琥珀/高危红）均正常；
  - 通过本地回环市场源完整走通「安装 easy-server → 下载 SHA-256 校验 → 权限弹窗显示『源签名已验』与来源公钥验签通过 → 安装成功 → 市场显示已安装 → 侧边栏『扩展插件 → 一键开服』自动挂载」；
  - 开服页声明式组件树（徽标、输入框、SpinBox、按钮组、进度条、日志视图）排版紧凑无重叠，点击「新增服务端配置」触发 `ctx.ui.update` 正确重渲染；切换开发者模式开关出现「全部能力已放开」状态与通知且后台运行状态显示同步；
  - 验证期间发现并修复：`PluginUiNode` 自定义 `data` 属性与 QML `Item.data` 默认属性冲突导致 Loader 不挂载、详情 `openFor` 先同步 `fetchReadme` 后 `open()` 导致内联 README 被 `opened` 守卫丢弃、`m_officialRegistry` 未随市场 `officialEntriesChanged` 同步、`m_marketplace.downloadRequested` 未连接下载器、`validateEntry` 值传递丢失 `sourcePublicKey` 来源字段、`authToken` 未传时 `QJSValue(undefined).toString()` 变成字符串 `"undefined"`、`rescan` 先发射 `pluginsChanged` 后启动运行时导致 `jsRunning` 过期。修复后全量测试复跑通过、GUI 日志无 QML 警告/报错。
- **发布包签名**：`plugins.json` 中全部官方条目 Ed25519 签名与 SHA-256 均已用项目私钥生成并核对公钥指纹；`itsl3-1.0.0-win64.zip`（顶层 `itsl3-win64/itsl3.exe`）与 `itsl3-1.0.0-linux64.tar.gz`（顶层 `itsl3/` 含可执行 `itsl3.sh`）完成打包与哈希核对，`update.json` 写入 Windows 包 SHA-256、大小与 Ed25519 签名。
- **未覆盖/如实说明**：未在真实 Windows 桌面实机运行（仅完成 MinGW 交叉编译与打包完整性检查）；`easy-server` 的 Mojang 外网下载开服未在 CI 内实跑（避免下载大文件，接口签名与 Java 路径已按代码核对）；同步 JS 死循环无法被 Qt 6.4 硬中断（已在文档明确说明）。

验证日期：2026-12-19

## 已在当前环境完成

- `itsl3_core` 无 Qt 构建：通过。
- `itsl3_core_tests`：通过，覆盖离线玩家名、UUID v3 位格式、Java 版本推荐、镜像源 URL、下载分片与降级策略、下载并发 / 分片数钳制、zip 安全解压（含路径穿越拒绝）、启动参数和崩溃规则。
- `itsl3_app_tests`（Qt Core）：通过，覆盖版本继承合并（同名库子版本覆盖、父库保留、客户端 jar 回退、id 保留）等。
- 完整 Qt 6.4.2 / QML 应用：编译与链接通过。
- QML 实机窗口（Xvfb 1280×820）：全部 7 个页面加载并渲染，日志无 QML 警告或错误。
- 界面验证（截图存于 `/workspace/itsl3-screenshots/`，现代扁平留白分层 + Lucide 线性图标集，截图裁剪为窗口区域 1200×780）：
  - 浅色 8 张 + 深色 4 张实机截图：首页（启动面板 / 已安装实例 / 最近日志 不等分三栏）、实例、下载（版本下载标签）、下载内的 Mod 搜索（输入 Sodium 的真实结果）、账号、诊断、提问题、设置；
  - 侧栏品牌区只显示 itsl3 与六棱柱斜杠标志（去掉了副标题小字）；实例列表、实例页与版本列表均显示等距草方块 GameIcon；
  - Mod 搜索已并入下载页分段标签，移除独立侧栏项与页面；实测输入 Sodium 返回 Modrinth 结果并显示 WebP 图标（当前 Linux 环境安装了 qt6-image-formats-plugins 提供 libqwebp.so，Windows 需 windeployqt 带上 qwebp）；
  - 侧栏品牌标志去掉蓝色圆角底块，直接绘制主题色六棱柱 + 底色镂空斜杠；GameIcon 改为 PCL2 原始草方块 PNG 资源，浅色 / 深色截图中实例与版本列表显示正常；
  - Forge 安装端到端：在仅含 1.20.1 原版 JSON + 客户端 jar 的数据目录中，通过下载页选择 Forge 安装，实测拉取 Forge 47.4.32 安装器并成功生成 `1.20.1-forge-47.4.32` 版本与 78 MB 依赖库，UI 显示完成提示且实例页列出该实例；安装中途取消会终止 Java 安装器并清理半成品版本与缓存安装器；测试数据目录为 `/tmp/itsl3-forge/xdg`、取消测试为 `/tmp/itsl3-forge-cancel/xdg`，未做完整启动游戏联调；
  - 样式检查：页面底色与卡片纯白分离、微弱柔和阴影、统一 8px 圆角、无分割线、三级字号与三级灰阶、首页仅“启动游戏”为蓝色主按钮、其余为浅底色 / 幽灵按钮、顶部账号胶囊缩小到右上角、侧栏收窄至 180px；下拉框展开样式实机截图确认；
  - 深色模式切换与重启持久化保持正常，最终已切回浅色；
  - 主题色切换（5 套预设）持久化并经重启验证；
  - 首页确认：自动选中已安装实例 rd-132211、显示推荐 Java / 内存、最近日志面板占位与已安装实例列表渲染；
  - 深色模式开关持久化（修复了 INI 布尔值回读被当作真值的问题）；
  - 账号页创建离线账号成功提示，重名 / 非法玩家名错误提示；
  - 下载页分页筛选（全部 / 正式版 / 快照 / 远古版）切换、加载器安装卡片布局、下载进度卡片布局；
  - 下载中暂停 / 继续 / 取消：进度条、速度行、暂停后仍可取消，取消后无残留 `.itsl3-part`。
- 端到端下载一：rd-132211（远古版）完整安装，760 个文件全部下载并通过 SHA1 校验；二次运行全部校验复用已有文件；natives 解压成功。
- 端到端下载二：1.20.1（正式版）完整安装，3665 个文件全部完成；过程中 30 次触发 4 分片多线程下载，实测峰值速度 26.36 MB/s。
- 下载引擎验证使用独立的 Qt Core/Network 驱动程序，直接链接 `VersionRepository`，数据目录隔离在临时路径。

- 界面二次改版验证（2026-12-20，截图存于 `/workspace/itsl3-screenshots/`）：重新编译后在 Xvfb 1280×820 实机渲染，浅色 8 张（首页 / 实例 / 下载 / Mod 搜索 / 账号 / 诊断 / 提问题 / 设置）与深色 4 张（首页 / 实例 / 下载 / 设置），应用日志无 QML 警告或错误；确认侧栏白色面板 + 发丝描边、卡片 12px 圆角与描边阴影、字号上调、首页左列不再留空、实例页仅选中行主按钮为蓝色、Mod 搜索标签切换正常；`itsl3_core_tests` 与 `itsl3_app_tests` 均通过。

- Forge 完整启动联调（2026-12-20）：数据目录 `/tmp/itsl3-forge-launch/xdg`（1.20.1 完整安装 3653 个文件 + Forge 47.4.32 安装结果，633 MB 资源 / 134 MB 库）；`VersionJson::resolve` 合并结果 mainClass=`cpw.mods.bootstraplauncher.BootstrapLauncher`、libraries=117、jvmArgs=27。
  - 修复项：平台规则抽为 `LaunchRules`（宿主 OS / 架构 / 版本 / features，natives 分类器按平台位数选择）；Forge 1.17+ 不再把父版本 1.20.1.jar 放入 classpath（修复 `java.lang.module.ResolutionException: Module minecraft contains package net.minecraft.server, module _1._20_1 exports ...`）；Fabric/Quilt 无 `downloads.artifact` 的库按 Maven 坐标推导路径（修复 `ClassNotFoundException: net.fabricmc.loader.impl.launch.knot.KnotClient`）。
  - 真实启动器界面验证：Xvfb 1280×820 + Java 17 + llvmpipe，设置页 Java 路径指向 `/usr/lib/jvm/java-17-openjdk-amd64/bin/java`，在首页点击 `1.20.1-forge-47.4.32` 的“启动” → 独立 Java 进程启动（`-Xms1024m -Xmx4096m`），加载界面显示 `Mod loading complete - 2 mods loaded` / `1.20.1-47.4.32`，主菜单左下角显示 `Forge 47.4.32 / Minecraft 1.20.1 / MCP 20230612.114412 / 2 mods loaded`，含 `Mods` 按钮；日志含 `Forge mod loading, version 47.4.32, for MC 1.20.1`、`Sound engine started`。截图：`/workspace/itsl3-screenshots/13-forge-launch.png`。唯一 ERROR 为 Linux 无文本转语音库 `flite`（Narrator 不可用，不影响启动）。
  - 回归：1.20.1 原版实际启动至 `Sound engine started`；Fabric 0.20.1（8 个文件安装）实际启动，日志 `Loading Minecraft 1.20.1 with Fabric Loader 0.20.1`、`Loading 4 mods`、`Sound engine started`；`itsl3_core_tests` / `itsl3_app_tests` 通过（新增平台规则、Maven 路径、Bootstrap 主 jar 用例）。
  - 未覆盖：Forge 取消 / 暂停路径本轮未重跑（沿用此前取消实测）；其他 Forge 版本、Quilt 启动、Windows 实机、进入存档未测。

- 外置登录联调（2026-12-20，LittleSkin + authlib-injector 1.2.8，SHA-256 与官方 latest.json 一致）：
  - 账号页真实操作：填入认证服务器 `https://littleskin.cn/api/yggdrasil`、真实 LittleSkin 账号（邮箱 + 密码）、`authlib-injector.jar` 路径，点击“登录并添加账号”；认证接口返回角色 `TestPlayer`（32 位无连字符 UUID），界面账号列表显示“外置登录 / 当前使用”，右上角账号胶囊与首页账号下拉同步为 `TestPlayer`，密码框自动清空；`accounts.json` 仅保存令牌、未出现密码；截图 `15-external-account.png`。
  - 点击首页“启动游戏”启动 1.20.1：Java 命令行含 `-javaagent:/tmp/itsl3-authlib/authlib-injector.jar=https://littleskin.cn/api/yggdrasil`、`--userType mojang`；游戏日志 `Environment: authHost='https://littleskin.cn/api/yggdrasil/authserver', accountsHost='http://127.0.0.1:46567/https/api.mojang.com', sessionHost='http://127.0.0.1:46567/https/sessionserver.mojang.com'`，`Setting user: TestPlayer`，`Sound engine started`；主菜单左下角显示 `Minecraft 1.20.1/LittleSkin`；除 Linux 缺少 `flite` 的 Narrator 警告外无认证错误；截图 `14-external-login.png`。
  - 测试使用含访问令牌的临时数据目录，验证后已删除，未提交仓库；文档中不记录账号凭据。
  - 未覆盖：Windows 下 DPAPI 令牌保护、其他皮肤站、其他游戏版本。

- 头像与默认语言验证（2026-12-20）：
  - 头像：使用外置账号 `TestPlayer`（LittleSkin）与离线账号 `Steve`，启动器启动后 `Backend` 请求 `https://littleskin.cn/avatar/player/TestPlayer`（200，image/webp 100×100），生成 `cache/avatars/<sha1>.png` 圆形 128px 缓存（4.3 KB）；右上角 22px 胶囊与账号页 40px 列表均显示真实皮肤头像，离线账号 Steve 保持首字母 S；日志无 QML 错误。截图 `17-avatar-chip.png`、`18-avatar-accounts.png`。
  - 默认语言：删除 `instances/1.20.1/options.txt` 后经界面点击“启动游戏”，启动器在启动前写入 `lang:zh_cn`；1.20.1 首次欢迎页（MC-259206，恒英文）点击 Continue 后主菜单为简体中文（单人游戏 / 多人游戏 / Minecraft Realms / 选项… / 退出游戏），截图 `16-chinese-launch.png`。另行验证 1.20.1 客户端 `Main` 无 `--lang` 选项（仅传 `--lang zh_cn` 时主菜单仍英文），故默认语言由 `options.txt` 保证。
  - 尊重已有选择：预置 `options.txt` 含 `lang:en_us` 后启动，文件保持 `lang:en_us` 不被覆盖。
  - `itsl3_core_tests` / `itsl3_app_tests` 通过。

- Java 运行时管理与自动下载（2026-12-20，Xvfb + 隔离数据目录）：
  - 启动后设置页自动扫描到 Java 17（OpenJDK PATH）与 Java 20（Azul Zulu JAVA_HOME）；列表显示版本、厂商、来源与路径，可点击切换，选择 Java 17 后 `settings.ini` 写入 `launch/javaPath`。
  - 点击“Java 21”下载：Adoptium API 返回 Temurin JRE 21.0.13.1，下载 52 MB tar.gz，SHA-256 校验通过，解压安装到 `runtimes/java-21`，`bin/java -version` 输出 `21.0.13.1`，列表新增“Java 21 · Eclipse Adoptium · 启动器下载”，状态行显示“Java 21 运行时已就绪”。
  - 启动校验：手动选择 Java 17 启动要求 Java 21 的测试实例，被拦截并提示“Java 版本不匹配：1.21.4 需要 Java 21，当前指定的是 Java 17…”且不产生新日志；切回“自动选择”后正常启动并使用 Java 21；指定不存在的 Java 路径时提示后回退自动并成功启动。
  - 自动下载：全新数据目录（仅检测到 Java 17 / 20、无 `runtimes/java-21`）中点击启动 1.21.4 测试实例，自动开始下载 Java 21，完成后自动继续启动；游戏日志输出 `ITS_L3_JAVA_VERSION=21.0.13.1` 与 `ITS_L3_JAVA_HOME=<dataRoot>/runtimes/java-21`，证明自动下载与自动选择均生效。
  - 单元测试新增 Java 8/17/21 `-version` 输出解析、厂商识别、最佳版本选择、Adoptium URL 与响应解析；`itsl3_core_tests`、`itsl3_app_tests` 通过。截图 `27-java-manager.png`、`28-java-mismatch.png`。
  - 未覆盖：Windows 实机下载（zip 解压与无控制台窗口）、Java 8 / 17 按钮完整下载（仅验证 API 可用）、ARM64 / x86。

- 版本管理与文件修复（2026-12-20，Xvfb + 隔离数据目录 `/tmp/itsl3-mgmt`，复用真实 1.20.1 / Forge / Fabric 库与资源）：
  - 实例页每行“更多”菜单完整显示 5 项（收藏、重命名、复制实例、校验并修复文件、删除实例）；点击收藏写入 `instances/1.20.1/instance.ini` 的 `favorite=true`，列表置顶并显示“已收藏”徽章。
  - 复制实例生成 `1.20.1-copy`：`versions/1.20.1-copy/1.20.1-copy.json` 的 `id` 已改为 `1.20.1-copy`、jar 同步改名、实例目录与存档复制完成，副本 `instance.ini` 清空名称与收藏；底部提示“已复制实例”。单元测试另行验证第二次复制生成 `-copy2`。
  - 重命名 `1.20.1` → `1.20.1-renamed`：`versions` 与 `instances` 目录、JSON / jar 文件名与 JSON `id` 全部更新；`1.20.1-forge-47.4.32` 与 `fabric-loader-0.20.1-1.20.1` 的 `inheritsFrom` 更新为 `1.20.1-renamed`，界面子实例显示“继承 1.20.1-renamed”；收藏标记保留。随后启动 `1.20.1-renamed` 成功：游戏日志出现 `Setting user: Tester`、`Backend library: LWJGL version 3.3.1 build 7`，堆栈与进程命令行显示加载 `1.20.1-renamed.jar`、natives 指向 `versions/1.20.1-renamed/natives`（测试后终止进程）。
  - 删除副本 `1.20.1-copy` 后 `versions/1.20.1-copy` 与 `instances/1.20.1-copy` 均移除，界面实例数变为 3 且提示“实例已删除”；尝试删除被继承的 `1.20.1-renamed` 被拒绝，目录保留，底部提示“无法删除 1.20.1-renamed：有 2 个加载器实例继承它（1.20.1-forge-47.4.32、fabric-loader-0.20.1-1.20.1），请先删除它们”。
  - 文件校验与修复：删除 `libraries/com/mojang/blocklist/1.0.10/blocklist-1.0.10.jar` 与资源对象 `objects/9d/9dd323…`（`panorama_overlay.png`）后点击“校验并修复文件”，面板实时显示进度（“正在校验文件 184 / 3630，已修复 1 个”），最终显示“校验完成：共检查 3630 个文件，修复 2 个，文件现已完整”；两文件恢复且大小正确；重命名后再次运行提示“共检查 3630 个文件，文件完整，无需修复”。
  - `itsl3_app_tests` 新增用例覆盖 `InstanceFiles` ID 校验（空、`..`、分隔符、冒号、保留设备名、超长、结尾点）、重命名与子版本 `inheritsFrom` / `jar` 更新、复制命名递增与副本设置清理、删除与路径穿越拒绝；`itsl3_core_tests` 与 `itsl3_app_tests` 全部通过。截图 `29-instance-actions.png`、`30-instance-rename.png`、`31-instance-delete.png`、`32-file-repair.png`。
  - 未覆盖：Windows 实机目录占用 / 权限失败、长路径与大实例复制耗时；版本 JSON 损坏需重装；旧版 natives 缺失后的重新解压未单独验证。

## 未在当前环境声称完成

- Windows MSVC 构建与 windeployqt 打包
- Windows 实际窗口渲染与交互检查
- Windows 实机上的 Minecraft 启动与进入存档（Linux 下 1.20.1 / Fabric / Forge 已进入主菜单）
- Windows 实机的外置登录（DPAPI 令牌加密）；其他皮肤站或其他游戏版本的外置登录
- 便携版数据目录实机验证
- NeoForge 加载器安装与启动；其他 Forge 版本组合与 Quilt 启动
- 整合包导入、陶瓦联机、插件加载器、微软登录、自动更新

Windows 验收命令见 `scripts/build-windows.ps1`。该脚本已提供，但当前 Linux 环境无法执行 PowerShell/MSVC 流程。

## 下载中心、实例设置与数据目录（2026-12-20）

- 构建与测试：Linux（Qt 6.4.2）Release 编译通过，`itsl3_core_tests` 与 `itsl3_app_tests` 全部通过；Windows 版用 Qt 6.4.2 MinGW + MinGW-w64 交叉编译（CMakeLists 修正 `/utf-8` 仅用于 MSVC），在 Wine 9.0 + Xvfb 下启动并确认主界面渲染。
- 下载中心：下载页 4 个标签（版本下载 / Mod / 光影 / 整合包）渲染正常；切换标签自动加载 Modrinth 热门内容（各 24 条）并显示图标、简介、作者、下载量与安装按钮；目标实例下拉可切换并显示 `MC 1.20.1 · Forge` 等摘要。
- Mod 一键安装：搜索 JEI → 选择 `1.20.1-forge-47.4.32` 实例 → 点击安装：自动解析前置 MezzConfig 并下载写入 `instances/1.20.1-forge-47.4.32/mods/mezz_config-1.20.1-forge-0.7.6.jar`（SHA1 校验通过）；主文件 `jei-1.20.1-forge-15.75.0.244.jar` 因沙箱到 Modrinth CDN 仅约 4 KB/s 未等待下载完成（已兼容 Modrinth 新版 `files[].url` 字段，旧 `downloads` 数组同样支持）。
- 实例设置：实例页点击 Forge 行的“设置”，填写显示名称 `Forge Test`、内存 2048、宽高 1280×720 保存后，`instances/1.20.1-forge-47.4.32/instance.ini` 写入 `[instance] name=Forge Test`、`[launch] memoryMb=2048 width=1280 height=720`；实例列表名称更新为 `Forge Test`；实际启动命令行出现 `-Xmx2048m --width 1280 --height 720`。
- 数据目录回退：将 `XDG_DATA_HOME` 指向不可创建路径后启动，自动回退到用户目录 `.itsl3` 并成功建目录与显示主界面；设置页新增自定义数据目录输入框 + 应用按钮（留空恢复默认，重启生效），默认数据目录不可写时的错误提示包含路径、原因与磁盘剩余空间（代码审查）。
- 截图：`/workspace/itsl3-screenshots/19-download-mod.png`、`20-download-shader.png`、`21-download-modpack.png`、`22-instance-settings.png`、`23-instance-saved.png`。
- 未完成验证：整合包完整安装（因 CDN 限速）、Windows 实机运行本轮的下载/实例设置功能。

## 微软正版登录（2026-12-20）

- 构建与测试：Linux Release 编译通过，`itsl3_core_tests` 与 `itsl3_app_tests` 全部通过；Xvfb + 软件渲染下验证账号页。
- 设备码流程：账号页点击“开始微软登录”，实时调用 `login.microsoftonline.com/consumers/oauth2/v2.0/devicecode` 返回 8 位代码（截图 `24-microsoft-login.png`），展示代码 / 复制 / 打开验证页面 / 取消；等待 15 秒以上轮询 `authorization_pending` 期间页面保持“等待验证”且无错误；点击取消后恢复初始态并停止轮询。
- 账号展示：构造微软账号记录后，账号列表显示“TestMS / 微软正版 / Minecraft Java Edition · 正版登录”，右上角胶囊同步；用本地 HTTP 提供的 64×64 测试皮肤（头部 8×8 为绿色）验证 `skin-head` 裁切，右上角与列表均显示绿色圆形头像（截图 `25-microsoft-account.png`）。
- 自动续期失败：将微软账号 `expiresAt` 设为过期且刷新令牌置为无效，点击实例“启动”后请求 `oauth2/v2.0/token`（`grant_type=refresh_token`）返回 `invalid_grant`，界面提示“微软账号续期失败：登录凭据已过期，请重新登录”且未启动 Java（截图 `26-microsoft-refresh-failed.png`）。
- 未在沙箱验证：浏览器输入设备码完成真实微软账号授权、Xbox/XSTS/档案完整成功链、正版账号启动进入服务器；Windows 实机 DPAPI 保存令牌。


## NeoForge 加载器（2026-12-21）

- 构建与测试：Linux Release 编译通过，`itsl3_core_tests`、`itsl3_app_tests` 全部通过（新增 `testNeoForgeCatalog`：旧版/现代元数据地址、`maven-metadata.xml` 解析与版本选择、显式版本校验、安装器文件名与 URL、Java 主版本映射）。
- 实测安装：隔离数据目录（`XDG_DATA_HOME=/tmp/itsl3-nf/xdg`）复用 1.20.1 原版与 libraries，调用 `installLoader("1.20.1", "neoforge")`：自动选择 1.20.1 旧版 `net.neoforged:forge` 的 47.1.106 安装器，预下载依赖库后运行 Java 安装器成功，生成 `versions/1.20.1-forge-47.1.106/1.20.1-forge-47.1.106.json`，界面识别为“MC 1.20.1 · NeoForge”。
- 启动：使用 NeoForge 实例启动，日志出现 `Setting user: Tester`、LWJGL 3.3.1，进入主菜单。
- Mod 联动：Mod 页目标实例可选 NeoForge 实例并显示“MC 1.20.1 · NeoForge”；安装 AppleSkin 后文件写入 `instances/1.20.1-forge-47.1.106/mods/`。
- 现代版本：1.21.1（21.1.268）安装器下载与安装成功生成 `neoforge-21.1.268` 版本 JSON（Java 21 + 1.21.1 资源已准备，实机进入主菜单待验收）。
- 截图：`33-loader-neoforge.png`（加载器下拉含 NeoForge）、`34-neoforge-mod-target.png`（Mod 页目标实例显示 NeoForge）。

## PCL2 式下载详细页（2026-12-21）

- 构建与测试：Linux Release 编译通过，`itsl3_core_tests`、`itsl3_app_tests` 全部通过；Xvfb + 软件渲染实测（隔离数据目录 `/tmp/itsl3-nf/xdg`）。
- 版本详情页：下载页搜索 `1.20.1` → 点击版本行进入详情页：头部显示版本号与“正式版”徽章；下载源卡片含自动选择 / 直连 Mojang / 仅使用镜像（单选即时写入设置）；模组加载器卡片列出不安装（原版）、Forge、NeoForge、Fabric、Quilt、OptiFine，实测探测结果显示 `Forge 47.4.32 可用`、`NeoForge 1.20.1-47.1.106 可用`、`Fabric 0.20.1 可用`、`Quilt 0.20.0-beta.9 可用`、OptiFine 显示“暂不支持此版本”；点击 Forge 后高亮并显示对勾，右上角显示“所选加载器 Forge 47.4.32”，底部文案变为“将安装 1.20.1 + Forge”；点击“确认下载”返回列表并出现下载进度卡（`下载 forge-1.20.1-47.4.32-installer.jar (1/1)`）。
- 内容详情页：Mod 标签选择 NeoForge 实例（`NeoForge Test`，摘要“MC 1.20.1 · NeoForge”），搜索 AppleSkin 并点击卡片进入详情：信息卡显示图标、标题、作者、分类、简介、下载量 / 更新时间 / 支持版本与 Modrinth 徽章，操作按钮“在 Modrinth 查看”“复制名称”；MC 版本筛选 chips 将当前实例版本 `1.20.1` 置于“全部”之后，其余按版本号降序；版本按 MC 版本分组并按版本号降序折叠展示。筛选 `1.20.1` 后分组自动展开：Fabric 版本标注“与当前实例不兼容”且安装按钮禁用；Forge 版本可安装，点击 `2.5.1+mc1.20.1` 的安装按钮后成功下载并写入 `instances/1.20.1-forge-47.1.106/mods/appleskin-forge-mc1.20.1-2.5.1.jar`（47428 字节）。
- 截图：`35-version-detail.png`（详情页选中 Forge）、`36-version-detail-loaders.png`（加载器可用版本列表）、`37-mod-detail.png`（Mod 详情页）、`38-mod-detail-versions.png`（1.20.1 筛选展开与兼容性标注）。
- 未在沙箱验证：Windows 实机上的详情页布局 / 滚轮滚动 / 点击命中；弱网下加载器探测等待时长；OptiFine 安装流程（当前恒为暂不支持）。

## 自动更新与公告（2026-12-20，v0.2.1-beta）

- 构建与测试：Linux Release 编译通过，`itsl3_core_tests`（新增 `AppVersion` 用例）与 `itsl3_app_tests`（新增 `UpdateFeed` 用例：更新清单字段校验、非 HTTPS 拒绝、SHA-256 格式、公告排序 / 去重 / minVersion-maxVersion / enabled 过滤）全部通过。
- 测试源：本地 `python3 -m http.server` 提供 `update.json`（版本 0.2.2、下载 `http://127.0.0.1:8765/itsl3-0.2.2-win64.zip`、带 SHA-256）与 `announcements.json`（重要 + 普通各一条），通过 `ITSL3_FEED_BASE` 指向；隔离数据目录 `/tmp/itsl3-feed-home`。
- 自动更新：启动后自动检查并后台下载，右上角药丸显示“重启安装 v0.2.2”，弹窗标题“更新已准备好”、显示当前版本 → 最新版本、发布说明、校验通过的进度条；Linux 下 `installSupported=false`，按钮显示“打开发布页”（Windows 上为“重启并安装”）。
- 公告：启动时弹出公告弹窗（共 2 条，重要公告置顶）；关闭公告后排队弹出更新弹窗，两者不叠加；关闭更新后不再重复弹公告（已读状态写入 `announcement/seen`）。
- 首页公告条：图标 + 级别徽章 + 标题 + 右侧日期 + 关闭按钮，正文两行截断，底部“查看发布记录 / 还有 N 条公告”。期间发现并修复日期文字与徽章重叠（Qt Quick Layouts：容器由不可见变可见时不会重排后加入的子项，改为不切换 `visible`）。
- 设置页：“更新与公告”卡片显示当前版本、状态、已就绪的更新卡、自动检查 / 自动下载开关、公告查看与刷新按钮、说明文案。
- 截图：`39-update-and-announcement-test.png`、`40-home-announcement-test.png`、`41-dialog-queue.png`、`42-update-dialog-after-announcement.png`、`43-home-announcement-banner.png`。
- 未在沙箱验证：Windows 实机的重启替换 exe、程序目录不可写降级、真实 GitHub 源的弱网表现。
- Windows 布局修正：Wine（Windows 风格滚动条）实测公告弹窗出现横向滚动条，原因是滚动区子项用 `Layout` 边距 + `width: availableWidth` 在滚动条占位后溢出；改为外层 `Item` 用 anchors 留边距并禁用横向滚动条，复测弹窗无横向滚动条、卡片边距正常（截图 `45-windows-announcement-fixed.png`）。

## 下载源 / 背景 / Mod 管理 / 崩溃增强 / 队列 / 工具箱（2026-12-20，v0.2.2-beta）

- 构建与测试：Linux Release 编译通过，`itsl3_core_tests`（新增 Modrinth 镜像 URL 映射、CrashDoctor 多规则 / 别名关键字 / 证据行用例）与 `itsl3_app_tests` 全部通过（2/2）。
- MCIM 镜像实测：`mod.mcimirror.top/modrinth/v2/project/AANobbMI` 返回 200；CDN 路径 302 重定向正常；经镜像下载 AppleSkin 47428 字节，SHA-1 与官方一致。
- 自定义背景：写入 `ui/wallpaper` 设置后主窗口铺满背景图、侧栏半透明、卡片不透明（截图 46-wallpaper.png）；"背景遮罩"滑块写 `ui/wallpaperTint`。
- Mod 管理：NeoForge Test 实例"更多"→"管理 Mod"显示 AppleSkin 图标 + 版本 2.5.1+mc1.20.1；开关切换 `.jar` ↔ `.jar.disabled` 重命名成功（修复 QFile::rename 相对路径缺陷后实测）；删除按钮实测（误点后经镜像恢复）。
- 下载队列：下载页 Mod 连装两个任务，第一个完成后自动开始第二个；队列卡片可见"排队中"项与移除按钮；第二个任务因 Lunge Fix 不支持 1.20.1 而正确失败。修复 NeoForge 1.20.1 实例装 Mod 的版本挑选（按 Forge 兼容映射）后 AppleSkin 安装成功。
- 工具箱：TestWorld 存档（512 KB）与截图缩略图正常显示；options.txt 八项配置读写一致，未涉及的 `lang:zh_cn` 保留；难度 / 游戏模式下拉回显修复（截图 47-toolbox.png）。
- 已知待验收：Windows 实机背景性能与工具箱布局、MCIM 在弱网下的命中率、整合包入队后的完整安装流程。

## CurseForge 免 Key / 热门推荐 / 公告已读（2026-12-20，v0.2.3-beta）

- 构建：Linux Release 编译零警告通过，`ctest` 2/2 通过（AppVersion / UpdateFeed / CrashDoctor / DownloadSource 镜像映射回归）。
- 热门推荐（Xvfb 实测截图）：打开下载页"Mod"标签即自动加载 Modrinth 热门（空关键词按下载量降序），页面直接列出 Fabric API（3.04 亿）/ Sodium（2.67 亿）/ Iris Shaders（2.03 亿）/ Entity Culling 等 24 条，无需先搜索；"光影 / 整合包"标签同机制。
- CurseForge 免 Key：设置页不再有 API Key 输入；搜索框粘贴 `https://www.curseforge.com/minecraft/mc-mods/appleskin` → cfwidget 解析出 AppleSkin 卡片（CurseForge 徽章、下载量 4.29 亿）→ 点进详情显示简介、版本分组（1.21.9 … 1.20.5-Snapshot）与"在 CurseForge 查看"。forgecdn 直链构造规则实测：`files/4573/208/appleskin-fabric-mc1.20-2.5.0.jar` 经 edge→mediafilez 302 下载，SHA-1 与 cfwidget 元数据一致。
- 公告已读：清空 settings.ini 的 `announcement/seen` → 启动弹出公告弹窗 → Esc 关闭后 seen 写入全部公告 ID → 再次启动不再弹窗；首页公告条仍正常展示。新公告 ID 下发后将重新弹窗（对老版本同样生效）。
- API Key 通道删除后全链路回归：Modrinth 搜索 / 详情 / 安装入队、下载队列、设置页构建无残留引用，启动 QML 无错误。
- 更新提示死循环修复（用户实测反馈）：应用版本在 main.cpp 硬编码为 0.2.2 且未随版本更新，v0.2.3 包自报 0.2.2，与 feed 的 0.2.3 比较永远"有更新"；安装重启后仍是 beta 包又继续下载。修复：①版本号改由 CMake `ITSL3_VERSION` 宏注入（`project(VERSION 0.2.3)`），消除硬编码；②更新检查改用 `AppVersion::isNewerIgnoringPre`（忽略 -beta 等预发布后缀，只比较数字主版本段），同主版本号的 beta 不再被 feed 提示。单测新增 5 条 compareCore / isNewerIgnoringPre 回归；Linux 与 MinGW 重建后实测：左下角显示 v0.2.3-beta、启动不弹更新、不自动下载（Linux 与 Wine 双验证）。v0.2.3 Release 资产与 update.json 的 SHA-256/size 已同步更新为 a411947c…/43840942。

## 版本绑定账户 / Java 文件选择 / 导出整合包（2026-12-20，v0.2.4-beta）

- 构建与测试：Linux Release 编译通过，`ctest` 2/2 通过（新增 `ZipArchive::compressDirectory` 压缩目录→解压往返回归，含 `mcbbs.packmeta` 与嵌套 `overrides/mods/demo.jar` 校验）。
- 版本绑定账户（Xvfb 实测）：实例设置弹窗新增"启动账户"下拉（跟随主界面账户 / Alice / Bob），Java 路径行新增"浏览…"按钮；下拉选择 Bob 后保存，`instances/1.20.1/instance.ini` 写入 `launch/accountId=acct-b`；`launch()` 优先取绑定账户，账户被删除时回退当前账户。
- 导出整合包（独立 Qt 测试程序端到端）：构造 demo-test 实例（mods、禁用 mod、config、saves、资源包、光影包、options.txt）→ `exportPackItems` 返回 8 项，各项 count/available 正确 → `saveInstanceConfig` 写入 accountId 回读一致 → `exportModpack` 生成 `DemoPack-1.0.0.zip`：`mcbbs.packmeta` 内容 `formatVersion 1`、`addons=[minecraft 1.20.1, fabric 0.16.9]`（加载器版本从 `net.fabricmc:fabric-loader:0.16.9` 库名正确提取）、`overrides/` 含全部勾选内容与 `.disabled` 后缀保留；重名导出自动追加时间戳。Xvfb 界面实测：实例页"…"菜单出现"导出整合包"入口。
- 未在沙箱验证：PCL2 / HMCL 实际导入导出包；Forge / NeoForge / Quilt 实例导出（逻辑覆盖，未逐一实测）；Windows 原生文件 / 文件夹对话框。

## 下载失败诊断 / 实例备份 / 导入已有游戏 / 更新签名（2026-12-20，v0.2.5-beta）

- 构建与测试：Linux Release 编译通过，`ctest` 2/2 通过（新增 Ed25519 验签三组回归：有效签名通过、篡改内容拒绝、篡改签名拒绝；测试向量来自 RFC 8032 固定私钥，与 python cryptography 签名互通）。
- 下载诊断与占用重试：新增 `DownloadDiagnosis.h` 分类（网络 / 磁盘写入 / 文件被占用 / 校验失败）；单线程与分片下载的写入结果全部检查（`write()` 返回值 + finished 尾包先写后关）；`commitPart` / `commitRepaired` 对被占用目标（errno EACCES/EPERM/EBUSY/EEXIST）保留已校验 `.itsl3-part` 并按 2/4/6 秒重试 3 次。编译与 ctest 通过；占用路径的 Windows 实机触发未在沙箱复现（Linux 下无法模拟共享冲突）。
- 启动前完整性检查（上轮遗留验证补完）：真实安装 1.21（3913 个资源对象全部 SHA-1 通过）后删除 7 个全景图资源文件，`launch()` 触发修复"共检查 3947 个文件，修复 7 个，文件现已完整"并继续启动流程（此前因无账号停止于账号检查，检查与修复链路本身已完整走通）。
- 备份与恢复（独立 Qt 测试程序 15/15）：备份 zip 生成；误删存档 + 新增 Mod 后恢复——存档还原且内容一致、mods 目录被替换、恢复前自动安全备份生成；修复了 backup.json 未 close 即压缩导致元数据为空的 bug。
- 导入已有游戏（同上测试）：扫描 fake-mc 目录发现 2 个版本；demo-ext 从库名识别为 fabric；导入后版本文件、inheritsFrom 父版本 1.20.1、共享 saves / mods 全部落位，实例页正常显示。UI 冒烟：应用启动无 QML 错误，导入的实例出现在首页与实例页。
- 更新签名：`update.json` 增加 `signature`（Ed25519 base64 detached，覆盖更新包字节）；客户端 SHA-256 通过后验签，失败拒绝安装；签名字段缺失时向后兼容。发布私钥存于构建环境（不入仓库），公钥内置客户端，已验证私钥派生公钥与内置常量一致。
- 未在沙箱验证：Windows 实机的文件占用触发、备份/导入的 FolderDialog 原生行为、迁移到另一台电脑的实机恢复。

## 导入已有游戏修复：Windows 路径归一化（2026-12-20，v0.2.6-beta）

- 用户实机反馈：选择 `D:\我的世界pcl2盗版`（目录下直接有 versions/）仍提示找不到版本。根因：QML 端对 FolderDialog 返回的 `file:///D:/...` URL 用 `slice(7)` 处理后残留 `/D:/...` 前导斜杠，且 `decodeURIComponent` 之外 Qt 对该形式路径解析失败，QDir 视为不存在。
- 修复：C++ 端 `normalizeLocalPath`（QUrl 解码 + 剥离盘符前多余 `/`）与 `resolveGameRoot`（所选目录 → `.minecraft` → 一级子目录逐级查找 versions/）；扫描结果附带实际游戏根目录 `root`，导入时使用；父版本链改用所选版本所在 versions 目录解析。
- 验证（bktest 全通过）：外层目录 + 嵌套 `.minecraft` 自动发现（含父版本 2 条）、root 指向正确、从外层目录导入成功且隔离存档落位、`file://` 与 percent-encoded 中文 URL 均接受；Xvfb 冒烟无新增 QML 错误。
- 未在沙箱验证：Windows 实机选择真实 PCL2 目录的端到端表现（逻辑已覆盖 `/D:/` 归一化与中文解码）。

## 导入引用模式：直接使用原目录（2026-12-20，v0.2.7-beta）

- bktest 全通过：link 模式导入成功（仅版本 JSON/jar + 父版本链入 itsl3）；`external/runDir` 正确指向原目录（版本隔离探测）；itsl3 数据目录无 saves/mods 拷入；`instanceMods` 从原目录列出 Mod；删除引用实例后原目录的存档与 Mod 完好无损。
- UI 冒烟：导入对话框"直接使用原目录 / 复制到 itsl3"单选正常，实例卡片"原目录引用"徽标显示，无新增 QML 错误。
- 发布：Windows zip SHA-256 `f531ff0dfffbaaebbb928cde4abd7e4cd8efb922d6229238ea9181c0d72cfd14`（43,964,302 字节），Ed25519 签名由发布私钥生成；Linux 便携包包内 Qt 全生效（0 个系统 Qt 映射），Xvfb 启动正常。
- 未在沙箱验证：外部实例的真实启动（工作目录指向原目录）端到端、与 PCL2 共用目录同时运行的表现。

## 体验优化：预设设置 / 任务中心 / 可操作错误提示（2026-12-20，v0.2.8-beta）

- 构建与回归：Linux 编译通过，ctest 全绿；bktest 30 项全通过（含 v0.2.7 引用模式与本轮全部既有用例）；offscreen 冒烟无新增 QML 错误。
- 下载预设：三档按钮 + 高级折叠在 QML 完成并编译，预设值反推逻辑（6/4=自动、2/1=稳定、12/6=高速、其他=自定义）经代码走查。
- 任务中心：tasksCenter 聚合（安装 / 整合包 / 修复 / 备份 / Java / 更新）与失败保留逻辑经代码走查；300ms 节流避免进度高频刷新；TasksPage 空态与失败重试 / 打开日志 / 去处理按钮编译通过，任务页未在沙箱实测真实运行中任务展示（待实机验收）。
- 可操作错误通知：actionNotice + runNoticeAction 接入安装失败（retryLastInstall 记录最近安装参数）、启动失败、手动修复失败（排除启动前自动检查场景）、备份 / 恢复失败；toast 按钮交互编译通过，待实机点击验收。
- 发布：Windows zip SHA-256 `f7e36af250149d4b7985e78c834fad1e96e548404b5ec4ec73218967696a44b4`（43,995,778 字节）+ Ed25519 签名；Linux 便携包包内 Qt 全生效，Xvfb 启动正常。

## 联机模块：陶瓦联机核心自动下载并启动（2026-12-21，v0.2.9-beta）

- 核心解压：新增 `TarGzArchive` 回归进 ctest——夹具 tar.gz（a.txt、dir/b.txt、bin/run.sh）解压 3 个文件、嵌套内容一致、POSIX 可执行位保留；含 `../evil.txt` 的恶意包整包拒绝且不落盘；`isSafeEntryName` 拒绝绝对路径 / 盘符 / 父目录。对真实陶瓦包（Linux 11.8MB、Windows 9.4MB exe + VCRUNTIME140.DLL）解压成功。
- 端到端（tctest，独立 Qt 测试程序，15 项全过）：干净数据目录 → `ensureAndStart()` 自动经 GitHub 下载 v0.4.2 → 解压出可执行核心 → 启动并读到 `/meta`（version 0.4.2）→ 初始 waiting → `hostRoom()` 进入 host-scanning → `leaveRoom()` 回 waiting → `joinRoom()` 进入 guest-starting → 回 waiting → `fetchLog()` 取到日志 → `stop()` 后进程退出 → 二次 `refresh()/ensureAndStart()` 0.4 秒内启动且不重复下载。另验证「已有实例占用全局锁」场景：手动先启动一个陶瓦核心后运行测试，自动接入已有实例（附属进程以 0 退出并写出端口），全部断言仍通过。
- 界面（Xvfb + xdotool 实机操作）：联机页初始显示「核心未下载」与「下载核心并启动」；鼠标点击后下载、解压并进入运行中（显示名默认「玩家」、待机卡片出现创建/加入房间）；点击「创建房间」进入「正在等待你的世界开放局域网」卡片；取消后输入示例房间码并「加入房间」进入「正在建立联机通道」卡片（NAT 难度显示）；无效房间随后转入「联机连接异常」卡片并自动展开日志（显示真实 Terracotta 日志）；「停止核心」后核心进程退出、回到「核心已就绪」。全程无新增 QML 错误（仅既有 InstancesPage palette 警告）。
- 发布：Windows zip SHA-256 `14cdf3b764333d5bf85db1ae74e3b490ef1d939fd7af4f72b32542d23cedd9d3`（44,083,073 字节）+ Ed25519 签名；Linux 便携包包内 Qt 全生效（0 个系统 Qt 引用），Xvfb 启动正常。
- 未在沙箱验证：Windows 实机下载/启动陶瓦核心、两台设备跨网络的真实联机流程、Windows 下 `VCRUNTIME140.DLL` 同目录加载。

## v0.3.0 无边框窗口、玻璃碎裂动画与 PCL2 图标（2026-12-23）

- 无边框窗口在 Linux Xvfb 与交叉编译 Windows 包中验证：自绘最小化 / 最大化（还原）/ 关闭三键、顶栏拖动、双击最大化、四边四角缩放；点击关闭、Alt+F4 与任务栏关闭均先播放 `GlassShatter.qml` 放射裂纹与碎片飞散淡出动画再退出。
- 实例页左侧「文件夹」栏按默认版本目录与各外部目录分组并显示数量与路径；`GameIcon` 按 PCL2 规则匹配方块图标（整合包 `PCL/Logo.png`、快照命令方块、远古圆石、Forge 铁砧、Fabric 布料、NeoForge 等），自定义图标写入 `PCL/Setup.ini` 的 `Logo` / `LogoCustom`，首页启动卡与实例列表同步显示。
- 发布附件：Windows `itsl3-0.3.0-win64.zip` 与 Linux `itsl3-0.3.0-linux64.tar.gz`。

## v0.4.0 QML 插件系统 Phase 2 与模组搜索下载增强（2026-12-25）

- 插件包与权限：新增 `.itslpack` 包安全校验（拒绝路径越界、符号链接、超限解压体积与不满足的 `minAppVersion`）；`PluginManager` / `PluginHostApi` / `PluginView` 以独立 `QQmlContext` 加载，上下文仅注入 `host` / `pluginInfo` / `appTheme`（`backend` 显式置空）。
- 权限逐项弹窗确认、`host` 方法按批准权限鉴权（首版 4 项：`instances.read / game.launch / account.read / shell.openUrl`）；官方源包校验 SHA-256 + Ed25519 签名，本地导入标记未签名并提示风险；加载失败显示熔断卡片（重试 / 停用）；启用的插件挂载为 `plugin:<id>` 页面并出现在侧边栏「扩展插件」分组。
- 模组搜索与下载：Modrinth / CurseForge 双源切换，CurseForge 免 Key（cfwidget + MCIM 兜底）模组递归安装必需前置依赖、支持 CF 整合包安装；内置 PCL2 中文词条映射（约 1.18 万条）支持中文名搜索；底层新增 `ILaunchHook` 与 `LaunchHookRegistry`。
- 发布：标签 `v0.4.0` 附 Windows zip 与 Linux tar.gz；`update.json` 升级至 `0.4.0`。

## v0.5.0 启动与实例管理大修、Mod 更新与整合包闭环（2026-12-25）

- 进程托管：游戏改由托管 `QProcess` 启动并实时写入 `logs/<实例>-<时间>.log`；关闭启动器不终止游戏，首页与实例页显示「运行中」徽标并可一键终止；非零退出或存在崩溃报告时自动收集日志尾部与 `crash-reports/*.txt`，匹配 19 条规则弹出崩溃诊断窗口（含一键校验修复与跳转诊断页）。
- Java 与内存预检：按 `javaVersion` / MC 版本计算 Java 上下限区间并自动选择区间内最优运行时，支持 `downloadFeature` 下载 Java 8 / 11 / 16 / 17 / 21（Temurin JRE，SHA-256 校验）；显式指定越界 Java 拦截并说明原因；32 位 Java + >3072 MB 内存拦截与系统可用物理内存提醒。
- 高级启动参数：全局与实例双层 JVM / 游戏参数合并去重、GC 模式、`log4j2` 参数、自动进服、离线皮肤与披风、启动前后命令（前命令失败中止）、启动最小化、Windows 独显优先；支持预览完整启动命令与导出 `.bat` / `.sh`；版本隔离可开关（natives 始终隔离），路径含 `!` / `;` 提前预警。
- Mod 与整合包：Mod 元数据覆盖 Fabric / Quilt / NeoForge / Forge（`mods.toml` / `neoforge.mods.toml` / `fabric.mod.json` / `quilt.mod.json` / `mcmod.info`）与图标缓存、后台异步扫描；Modrinth SHA-1 检查更新与一键更新全部（多候选源与哈希失败换源）、多选批量启停/删除、拖拽 `.jar` 安装；整合包默认导出标准 `.mrpack`（sha1/sha512 索引 + `overrides/mods/` 离线保底），本地导入支持 `.mrpack` / CurseForge / HMCL / MultiMC / MCBBS 五种格式。
- 测试与发布：`ctest` 全量通过；Windows MinGW 交叉编译通过；Release `v0.5.0` 上传 Windows / Linux 双包并更新 `update.json` 与 `announcements.json`。

## v0.5.1 插件系统 Phase 3：启动钩子、10 项权限与官方签名插件（2026-12-25）

- 自动化测试：`ctest` **8/8 全部通过**（2026-12-25 复核）——`itsl3_core_tests`、`itsl3_icon_tests`、`itsl3_content_tests`、`itsl3_launch_hook_tests`、`itsl3_plugin_tests`、`itsl3_launch_mod_tests`、`itsl3_app_tests`、`itsl3_backend_tests`。
  - `itsl3_plugin_tests` 新增：10 项权限目录与中文标题、未授权 `host` 调用拦截、JS 启动钩子注入/覆盖/重复注册、`QJSEngine` 析构后安全跳过与宿主析构自动清理钩子。
  - `itsl3_backend_tests`（BackendSmokeTests）新增：真实 Backend 下插件安装，`previewLaunchCommand` 验证钩子 `jvmArgs` 插入 `mainClass` 前、`cancelled` 取消启动并给出原因、钩子 JS 抛异常跳过不阻断、`disablePlugin` 后钩子立即移除不再生效。
- Windows MinGW 交叉编译通过（产物位于构建目录 `build-win`）。
- 官方插件与源：`plugins.json` 上架 `quick-launch` 1.0.1（快捷启动面板）与 `jvm-tuner` 1.0.1（JVM 参数调优助手），包文件名带版本号（`plugins/packages/*-1.0.1.itslpack`）避免 Raw CDN 旧缓存；仓库根 `plugins.json` 已提交到 `main` 并在线核对返回 1.0.1。
- Xvfb GUI 端到端：从线上官方源下载插件，弹窗显示「官方签名 / Ed25519 校验通过」与权限说明，确认后安装成功；`quick-launch` 实例卡片正常渲染（修复过 `ScrollView` 内 `parent.availableWidth` 导致的宽度 NaN 空白问题）；`jvm-tuner` 开启开关显示注入 5 条 JVM 参数，切换到实例页点击「预览启动命令」在 `mainClass` 前看到注入的 `-XX:+UseG1GC -XX:MaxGCPauseMillis=100 -XX:G1NewSizePercent=20 -XX:G1MaxNewSizePercent=40 -Dlog4j2.formatMsgNoLookups=true`。
- 发布物核验（Release `v0.5.1`，commit `12155ae`）：
  - `itsl3-0.5.1-win64.zip`：45,101,892 字节，SHA-256 `589f8cda3518f261ca8d466241c1cf81edac73d924198f7547075d21324dc802`；回下线上包校验 SHA-256 与 Ed25519 detached 签名通过，`update.json` 版本 `0.5.1` 一致。
  - `itsl3-0.5.1-linux64.tar.gz`：32,586,995 字节，SHA-256 `52aa8eaf3aad39c9a77a3889a04e853d2bea2a3e0d9a2345cd856e09398f897c`；顶层目录 `itsl3/`，启动脚本 `./itsl3/itsl3.sh`。

### 发布前稳定性加固
- 修复覆盖安装测试偶发失败：`ctxBeforeOverwrite` 改用 `QPointer` 验证旧实例确已销毁（裸地址比较会受 tcache 堆地址复用误判）。
- `InternalFsGuard` 释放时设置 1.2s 自动热重载冷却窗口，拦截安装/卸载/重载完成后异步投递的 inotify 迟到通知，避免内部安装后被多自动重载一次。
- 修复后连续运行 `itsl3_plugin_tests` 20 轮零失败，完整 `ctest` 8/8 通过。

## v1.2.0 统一纯 JS 插件路线与代码/仓库精简（2026-12-26）

- 架构收敛：整体删除旧 QML 插件路线（`PluginView`、独立 `QQmlContext`、`PluginPageHost.qml`）与旧 `PluginHostApi` 兼容层，只保留 `main.js` 导出 `apply(ctx)` 一条路线；新增 `ctx.instances` / `ctx.storage` / `ctx.shell` 与 `ctx.hasPermission`，权限目录保持 20 项。声明式 UI 新增 `patchNode` `children` 子树替换与 `input` `live` 实时输入模式（局部刷新不重建同级搜索框，避免输入失焦）。
- 官方插件与仓库整理：`quick-launch` 2.0.0 用新声明式 API 1:1 重写（一键启动/终止、运行徽标、实时搜索、账号切换、目录打开、Mod 速管弹窗），`jvm-tuner` 2.1.0 迁移 `ctx.storage`；源码统一归入 `plugins/src/`，签名包仅保留当前在售版本于 `plugins/packages/`，`examples/plugins/hello-itsl3` 更新为新 API 模板。清理 `PluginManager`/`Backend` 死代码与冗余状态、未引用图片、过期历史插件包和多余 CMake include；相对 v1.1.0 净减少约 705 行（删除 1729 行 / 新增 1024 行）。
- 自动化测试：Linux Qt 6.4.2 下 `ctest --output-on-failure` **8/8 全部通过**；`itsl3_plugin_tests` 连跑 **10 轮 0 失败**（含 `patchNode children`、新权限作用域、`quick-launch` 声明式树与局部刷新断言）。
- Xvfb 实机 GUI 验证（隔离数据目录预装 `quick-launch` 2.0.0 与 `jvm-tuner` 2.1.0 并授予权限）：主界面布局、内置导航顺序与原版一致；侧边栏「扩展插件」分组正确显示「快捷启动面板」，点击进入页面标题、实例计数、搜索框与空实例提示卡片均正常渲染；搜索框连续输入字符后仍保持焦点（局部刷新生效）；`Ctrl+K` 命令面板可正常打开、`Esc` 关闭；运行日志无 QML/JS 报错。插件页两插件均显示「官方签名」「已授权」权限标签与「后台脚本运行中」。
- 发布核验：Windows MinGW 交叉编译通过（`itsl3.exe` 含 `itsl3/1.2.0` UA 与 `.rsrc` 图标资源段）；双平台包上传 Release 后从公共下载 URL 回下载核对 SHA-256 与 Ed25519 签名一致，`update.json` 升级至 `1.2.0`。

## v1.2.1 手动选择更新与便携单 EXE 应用内自更新（2026-12-26）

- 更新策略：移除后台自动下载逻辑与 `update/autoDownload` 设置项，检测到新版本仅弹更新对话框，按钮为「不更新」（跳过该版本，下版本再提醒）与「更新」（点击后才下载）。保留启动时/每 6 小时自动检查开关。
- 单 EXE 自更新：NSIS 外壳在缓存目录写入 `portable-launcher.path`（每次启动刷新为当前 `$EXEPATH`）；`Backend` 据此识别便携单 EXE 模式，`UpdateFeed::selectPackage` 优先选择 `exeDownloadUrl`/`exeSha256`/`exeSignature`，下载新 EXE 校验哈希与签名后通过 PowerShell 脚本等待旧进程退出、覆盖外部 EXE 并重新启动。zip 模式保持原 zip 解压覆盖流程，`update.json` 的 zip 字段保持兼容旧客户端。
- 验证：全量 `ctest` 8/8 通过（新增 `selectPackage` 选择/回退/非 https 拒绝用例）；Xvfb 隔离环境使用本地 `ITSL3_FEED_BASE` 模拟 v9.9.9 新版本：更新弹窗正确显示「不更新 / 打开发布页 / 更新」且未触发后台下载；点击「不更新」后 `settings.ini` 写入 `skipVersion=9.9.9`，重启应用不再弹出更新对话框；日志无 QML/JS 报错。NSIS 单 EXE 经 7z 解包逐文件比对 693 个文件 SHA-256 一致。

## v1.2.2 多源择优更新与自动化发布脚本（2026-12-26）

- 问题定位：实测 `raw.githubusercontent.com` 与 README 均已是 1.2.1，但 `cdn.jsdelivr.net/gh/8555uuy/itsl3@main/update.json` 边缘节点缓存停在 `1.1.0`（调用 `purge.jsdelivr.net` 官方清缓存后恢复 1.2.1）。客户端原先 `fetchFeedUrl` 只按网络成功回退、不按版本新旧择优，一旦 raw 超时回退到缓存旧版的 jsDelivr，1.1.0 用户会收到「已是最新」误判，插件（`minAppVersion: 1.2.0`）与启动器双双无法升级。
- 修复：`feedUrls` 默认三源改为 `releases/latest/download/<file>`（Release 固定资产，无分支缓存）、raw、jsDelivr；`checkForUpdates` 改用 `fetchAllFeeds` 并发收集全部响应，经 `UpdateFeed::pickBestManifest` 选出主版本号最高的合法清单（下载包仍须通过 SHA-256 + Ed25519 验签才会安装）。`ITSL3_FEED_BASE` 支持逗号分隔多源便于测试。
- 自动化发布：新增 `scripts/release.py`（纯标准库，内置 RFC 8032 Ed25519 签名并通过官方测试向量与 PyNaCl 交叉自验）及 `scripts/release.ps1` 封装。脚本内置版本预检、双包哈希与签名、`update.json` 作为 Release 资产上传、公共 URL 回下载验签、git 推送、jsDelivr 自动 purge 与三源轮询一致性验收（任一源版本或哈希不一致则退出码非零）。
- 验证：`ctest` 8/8 通过（含 `pickBestManifest` 单测）；Xvfb 双本地源模拟实测：`ITSL3_FEED_BASE` 指向源 1（`version=1.1.0`）与源 2（`version=1.2.3`），客户端正确弹出「发现新版本 v1.2.3（当前版本 v1.2.2）」而非误判已是最新，运行日志无 QML/JS 报错。


## v1.3.0 插件开发工作台与 ctx.dev 桥验证（2026-12-26）

- 全量 `ctest` 8/8 通过（含 `itsl3_plugin_tests` 新增 v1.3.0 用例）：
  - `ctx.dev` 权限守卫：未授予 `files.fullAccess` 时 `syncPermissions` 返回 `ok:false`、`pluginsDir` 返回空；授予后调用 `syncPermissions` 只授予目标 `plugin.json` 声明内的权限交集（`network.http` 未声明不被越权授予），延后重启在事件循环后生效。
  - 工作台在真实 `QJSEngine` + `PluginRuntime` 启动注册唯一页面，`textarea` `live` 属性经 `normalizeNode` 保留；触发编辑器 `onChange` 与「保存并热重载」按钮回调后目标 `main.js` 写入修改代码；触发「一键生成模板」后 `plugin.json` 落盘。
  - 预览沙箱交互：触发预览内「点我测试」按钮回调后，代理 `ctx.ui.patchNode` 将预览树 `counter-text` 更新为「按钮已点击 1 次」；越权 `net`/`processes`/`shell.openUrl` 被拦截记录日志，JS 异常与权限拒绝写入 `logView`。
  - 签名闭环：工作台纯 JS Ed25519（OpenSSL Node crypto 交叉验证 25 组公钥、125 个签名全部通过）产出的 `.itslpack` 经宿主 C++ `itsl3::verifyEd25519` 校验通过；`ctx.server.listen` 本地 HTTP 源可下载到字节完全一致且验签通过的包。
- Xvfb 真实 GUI（隔离便携数据目录、预装官方签名 `plugin-workbench-1.0.0.itslpack`）：
  - 工作台页面及 5 个页签切换渲染正常，日志无 QML/JS 报错；生成目标插件后工作台页面保持显示（验证 `StackLayout` 绑定循环修复）。
  - 点击「一键打包 + 自签 + 启动本地源」后外部 `curl http://127.0.0.1:18765/plugins.json` 与 `.itslpack` 下载成功，SHA-256 与自签公钥 Ed25519 验签通过；`market-sources.json` 自动写入「工作台本地源」。
  - 点击「从市场一键安装」弹出原生安装预览窗：绿色「源签名已验」徽章与「来源插件源签名校验通过（工作台本地源）」提示；点击「确认安装」提示安装成功，`state.json` 写入 `sourceVerified: true`。
