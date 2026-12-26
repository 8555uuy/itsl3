# itsl3

itsl3 是一个全新自研的 Windows Minecraft: Java Edition 启动器（另提供 Linux x86_64 便携包）。当前最新版本为 **v1.3.0**（2026-12-26 发布），技术栈为 C++17、Qt 6、QML、CMake。

- GitHub 仓库：<https://github.com/8555uuy/itsl3>
- 最新版本发布页：<https://github.com/8555uuy/itsl3/releases/tag/v1.3.0>
- Windows x64 便携单文件（推荐）：<https://github.com/8555uuy/itsl3/releases/download/v1.3.0/itsl3-1.3.0-win64.exe>（双击即运行，无需解压安装；首次运行自动释放运行文件，之后秒开）
- Windows x64 压缩包（备用）：<https://github.com/8555uuy/itsl3/releases/download/v1.3.0/itsl3-1.3.0-win64.zip>（解压后运行 `itsl3-win64/itsl3.exe`）
- Linux x86_64 下载：<https://github.com/8555uuy/itsl3/releases/download/v1.3.0/itsl3-1.3.0-linux64.tar.gz>（解压后运行 `./itsl3/itsl3.sh`）
- 全部历史版本：<https://github.com/8555uuy/itsl3/releases>
- 问题反馈：<https://github.com/8555uuy/itsl3/issues>

## 当前已经实现

- 官方版本清单（正式版、快照、远古版）获取与筛选
- 官方源 / BMCLAPI / Modrinth MCIM 镜像自动回退，也可手动锁定其中一个源（Modrinth API 与 CDN 失败自动切换 MCIM 镜像）
- 原版版本 JSON、客户端、运行库、natives、资源索引与资源对象下载
- **下载引擎借鉴 PCL2**：文件级 6 并发、单文件 Range 分片并发（≥2 MiB 分 4 片）、首次失败关闭多线程降级单线程重试、全部源轮询完后退避重试 2 轮；并发与分片数可在设置页调整（1–16 / 1–8）
- 下载前自动测速并排序下载源，支持暂停 / 继续 / 取消与 `.itsl3-part` 断点续传
- 文件 SHA1 校验、已校验文件复用、`.itsl3-part` 断点续传与自动换源
- 下载进度、已完成 / 总文件数、实时速度显示
- Fabric / Quilt / Forge / NeoForge 加载器一键安装与继承版本合并；Forge 与 NeoForge 走官方安装器无界面模式，安装前由启动器预下载依赖库，支持进度与取消清理
- 完整启动链：版本继承合并、平台规则（os / arch / version / features）、Forge 1.17+ BootstrapLauncher 与 Fabric Maven 库路径
- 默认版本隔离的实例目录；实例设置可单独配置显示名称、Java 路径、内存上限与窗口尺寸（留空跟随全局，启动时生效）
- 下载中心（PCL2 式分类）：版本下载 / Mod / 光影 / 整合包；Mod 与光影按所选实例的 MC 版本与加载器自动匹配并安装到对应目录，Mod 自动安装必需前置；整合包（Modrinth `.mrpack`）自动安装对应游戏版本、加载器、Mod 文件与 overrides 并创建实例，支持 NeoForge 整合包
- 下载详细页（借鉴 PCL2）：点击任意游戏版本进入版本详情页，选择下载源（自动 / 直连 Mojang / 仅镜像）与模组加载器（原版 / Forge / NeoForge / Fabric / Quilt / OptiFine），实时探测并显示各加载器可用版本，暂不支持的版本置灰；点击 Mod / 光影 / 整合包卡片进入内容详情页，展示信息卡、分类与操作按钮（在 Modrinth 查看、复制名称），按 MC 版本 chips 筛选、按版本号降序分组折叠展开，可逐版本安装并标注与当前实例的兼容性
- 数据目录健壮性：默认目录不可写时自动回退到可写目录，设置页可指定自定义数据目录（重启生效）；写入失败会提示具体路径、磁盘剩余空间与排查建议
- 离线账号与标准 offline UUID
- 微软正版账号登录：OAuth 2.0 设备码流程（浏览器输入验证码，启动器不接触微软密码）→ Xbox Live → XSTS → Minecraft 服务，自动读取正版档案、皮肤头部头像；令牌（访问令牌 + 刷新令牌）使用 DPAPI 加密保存，启动前自动续期
- authlib-injector 外置登录认证，密码不保存；Windows 下令牌使用 DPAPI 加密
- 账号皮肤站头像：外置账号按皮肤站 `/avatar/player/<角色名>` 拉取并裁剪为圆形缓存，显示在右上角胶囊与账号列表；离线账号回退首字母
- 默认简体中文：实例未指定语言时自动写入 `options.txt` 的 `lang:zh_cn`（1.10 及更早为 `zh_CN`），不覆盖玩家在游戏内改过的语言；新版参数格式同时附带 `--lang zh_cn`
- Java 运行时管理（借鉴 PCL2）：自动扫描 PATH / JAVA_HOME / 常见安装目录与启动器下载目录，列出各 Java 版本、位数（32/64 位）、厂商与来源，点击即可设默认；设置页可一键下载 Java 8 / 11 / 16 / 17 / 21（Eclipse Temurin JRE，保存到数据目录 `runtimes`，SHA-256 校验，显示下载进度）
- **PCL2 式 Java 版本区间**：按 `javaVersion` / MC 版本推导主版本上下限区间，自动选择区间内最优 Java（支持 `downloadFeature` 映射到 8/11/16/17/21）；显式指定的 Java 低于下限或高于上限均拦截并给出原因；32 位 Java 配大于 3072 MB 内存时拦截；自动检测系统可用物理内存并提醒
- **托管式游戏进程与崩溃自动诊断**：游戏日志实时写入 `logs/<实例>-<时间>.log`（窗口/控制台不再丢日志），关闭启动器不杀游戏；非零退出或异常退出时自动收集日志尾部与最新 `crash-reports/*.txt` 匹配崩溃规则，弹出崩溃诊断窗口（摘要、修复建议、打开完整日志、一键校验修复、转到诊断页）；首页与实例列表显示“运行中”徽标并支持一键终止
- **实例高级启动参数**：全局与实例双层 JVM/游戏参数合并覆盖、GC 选择（自动/G1/ZGC/不指定）、`log4j2` 修复参数、自动进服（`--server` / Quick Play）、离线皮肤与披风、启动前/启动后自定义命令（前命令失败中止启动）、启动时最小化启动器、独显优先（Windows `GpuPreference`）、可用内存提醒；支持**预览完整启动命令**与**导出 `.bat` / `.sh` 启动脚本**
- **版本隔离可开关**：默认开启（独立游戏目录），关闭后存档/Mod 等使用 `versions/<id>`，而 natives 始终按实例隔离避免多实例冲突；实例路径含 `!` / `;` 时提前预警
- **Mod 管理与更新增强**：支持解析 Fabric / Quilt / NeoForge / Forge（mods.toml、neoforge.mods.toml、fabric.mod.json、quilt.mod.json、mcmod.info）元数据与图标并异步扫描；Modrinth 按 SHA-1 检查更新、一键更新全部、多候选下载源与哈希失败自动换源；支持多选批量启用/禁用/删除、导入本地 `.jar` 与拖入 `.jar` 安装
- **整合包全格式闭环**：导出默认标准 **Modrinth `.mrpack`**（附 sha1/sha512 索引，Modrinth 反查不到的 Mod 自动放入 `overrides/mods/` 保底自包含），也可选经典 MCBBS zip；导入支持本地或拖拽 Modrinth `.mrpack`、CurseForge zip、HMCL、MultiMC、MCBBS 五种格式（后台解压不阻塞界面）
- 版本管理（借鉴 PCL2）：实例“更多”菜单支持收藏（置顶）、重命名、复制与删除；重命名同步修改 `versions` / `instances` 目录名、版本 JSON 与继承该版本的加载器实例引用，保留存档 / Mod / 配置；复制生成独立 `<id>-copy` 副本并清除自定义名称与收藏；删除前二次确认并列出将删除的目录，被其他加载器实例继承的基础版本会被拒绝删除以避免破坏依赖
- 文件校验与修复：按合并后的版本 JSON 检查客户端 jar、全部库与 natives 分类器、资源索引与全部资源对象；缺失或 SHA-1 不匹配的文件从官方 / 镜像源重新下载并校验，重新解压旧版 natives；实例页显示进度、修复数量与失败清单
- 内存和分辨率设置、版本对应 Java 推荐
- 新版 arguments 与旧版 minecraftArguments 启动参数解析
- 分离进程启动游戏，启动器退出不会强制结束游戏
- Modrinth 实时搜索 Mod、光影与整合包，结果展示图标、简介、作者与下载量
- NeoForge 加载器安装：自动区分 1.20.1 旧版 `net.neoforged:forge` 与 1.20.4+ `net.neoforged:neoforge` 安装器，按游戏版本自动选择对应 Java 版本并解析 `install_profile.json` 预下载依赖库，失败自动换源
- **自动更新**：启动时检查仓库 `update.json`，发现新版本后台下载并校验 SHA-256，右上角提示可一键重启安装（更新包解压到程序目录后重启）；可跳过某个版本；设置页可关闭自动检查 / 自动下载
- **启动器公告**：读取仓库 `announcements.json`，首页展示最新一条（可关闭），重要公告启动时弹窗；公告与更新弹窗不会叠加；设置页可查看全部公告与手动刷新
- 本地崩溃规则诊断与 GitHub Issues 预填反馈（19 条规则：Java 版本 / 内存 / Mod 冲突 / 显卡驱动 / 网络 / 文件占用 / 登录凭据等，附证据行与处理建议）
- **Mod 管理**：实例"更多"→"管理 Mod"，列出已装 Mod（解析 fabric.mod.json / mods.toml 元数据与图标），支持启用 / 禁用（`.disabled` 后缀）、删除与搜索
- **下载队列**：Mod / 光影 / 整合包安装不再互斥，忙碌时点击"安装"自动排队，队列卡片显示进行中状态与排队项，可随时移除，任务完成后自动开始下一个
- **实例工具箱**：存档列表（大小 / 时间 / 删除 / 打开目录）、截图缩略图（点击打开、快捷删除、打开目录）、常用游戏配置（渲染距离 / 模拟距离 / 最大帧率 / GUI 缩放 / 难度 / 游戏模式 / 失焦暂停 / 自动跳跃，直接编辑 options.txt，其余键保留）
- **自定义背景**：设置页可选本地图片铺在主窗口底层（PNG / JPG / WebP / BMP），侧栏自动半透明，遮罩浓度可调
- 浅色 / 深色、主题色、减少动画、高对比度设置
- 不依赖 Qt 的核心库与核心单元测试（含下载调度策略测试）

## 尚未完成（后续迭代）

官方插件生态继续扩充（当前已上架 `easy-server`、`quick-launch` 与 `jvm-tuner` 三款官方签名插件）；Sidecar 独立进程插件与更强的跨进程沙箱隔离；NeoForge 整合包与 Quilt 启动实测；首页资讯；远古版本（1.6 以前）资源迁移；OptiFine 在线安装。光影安装后需要在实例中安装 Iris 或 OptiFine 才能生效。更新包与官方插件包均已支持 SHA-256 与 Ed25519 数字签名校验。

加载器安装（Forge / NeoForge 官方安装器）目前只支持取消、不支持暂停；其他 Forge 版本组合尚未逐一实测。

**已在 Linux 云主机（Qt 6.4.2 + Xvfb + Java 17 + llvmpipe）完成**：核心库与完整 Qt/QML 应用编译链接、单元测试、全部页面浅色 / 深色渲染、rd-132211 与 1.20.1 端到端安装，以及 1.20.1 原版、Fabric 0.20.1、Forge 47.4.32 实际启动进入主菜单（Forge 主菜单显示 `2 mods loaded`），并用 LittleSkin 真实账号完成外置登录添加账号与启动注入联调（主菜单显示 `Minecraft 1.20.1/LittleSkin`）。并在 Linux 上验证了下载中心（Mod / 光影 / 整合包）、实例设置与数据目录自动回退。Windows 界面显示、打包、DPAPI 令牌加密与真实游戏启动（进入存档）仍需在你的 Windows 电脑上验收。

## Windows 一键构建

准备：

1. 安装 Visual Studio 2022，并勾选“使用 C++ 的桌面开发”。
2. 安装 Qt 6.5 LTS 的 MSVC 64 位组件（Qt Quick、Qt Quick Controls 必须包含）。
3. 安装 CMake 3.21 或更新版本。

在“x64 Native Tools Command Prompt for VS 2022”或 PowerShell 中执行：

```powershell
cd itsl3
.\scripts\build-windows.ps1 -QtDir "C:\Qt\6.5.3\msvc2019_64"
```

脚本会编译 Release、运行核心测试、调用 `windeployqt` 补齐 Qt/QML 运行库。程序位于：

```text
build-windows\Release\itsl3.exe
```

如果 Qt 的目录不同，修改 `-QtDir` 即可。

## 只编译核心（无需 Qt）

```bash
bash scripts/build-core.sh
```

## 数据目录

- 安装版：`%APPDATA%\itsl3`；若该目录不可写，会自动回退到 `%LOCALAPPDATA%\itsl3`、用户目录 `.itsl3` 或程序旁 `data`（逐级探测可写）
- 便携版：在程序目录新建空文件 `portable.flag`，或创建 `data` 目录；数据会写入程序旁的 `data`（同样需要可写）
- 自定义：设置页“数据与反馈 → 数据目录”可填入自定义目录后点“应用”，重启启动器后生效
- 版本隔离：默认开启，每个实例拥有独立游戏目录；实例设置保存在 `instances/<实例>/instance.ini`
- 写入失败提示：版本安装/资源保存/整合包文件写入失败时会显示具体路径、错误原因与该磁盘剩余空间

## 自动更新与公告（维护者）

两者都由仓库 **main 分支根目录**的两个 JSON 控制，启动器从 `raw.githubusercontent.com` 读取（失败时回退 jsDelivr），改完推送即可生效，不需要重新发版：

`announcements.json` —— 公告列表：

```json
{
  "announcements": [
    {
      "id": "唯一 ID（已读状态按它记录）",
      "title": "标题",
      "date": "2026-12-20",
      "level": "important | warning | success | info",
      "pinned": true,
      "content": "正文，可用 \\n 换行",
      "link": "https://github.com/8555uuy/itsl3/releases",
      "linkText": "查看发布记录",
      "minVersion": "0.2.1",
      "maxVersion": "0.2.9",
      "enabled": true
    }
  ]
}
```

`update.json` —— 最新版本清单（发布新版本后填写）：

```json
{
  "version": "1.2.2",
  "tag": "v1.2.2",
  "publishedAt": "2026-12-25",
  "notes": "更新说明",
  "pageUrl": "https://github.com/8555uuy/itsl3/releases/tag/v1.3.0",
  "downloadUrl": "https://github.com/8555uuy/itsl3/releases/download/v1.3.0/itsl3-1.3.0-win64.zip",
  "sha256": "28f2f2f8405d9a835f58ebf7a0c4fe6f00ca37c01232b1fe9a2b4b80c3f55c14",
  "signature": "安装包文件内容的 Ed25519 detached 签名（base64，64 字节签名）",
  "size": 45727979,
  "mandatory": false
}
```

发布流程：交叉编译或 Windows 本机编译 → 打包 `itsl3-<版本>-win64.zip`（顶层目录 `itsl3-win64/`）→ 在 GitHub 创建 Release 并上传 → 计算 `sha256sum` 并用发布私钥对安装包原始字节做 Ed25519 签名 → 更新 `update.json` 推送。启动器会下载安装包、校验 SHA-256 与 Ed25519 签名（公钥内置在程序中）、解压覆盖程序目录并重启；程序目录不可写（例如装在 `Program Files`）时会改为打开发布页。


## 插件系统（DSH 风格 `ctx` + QML，1.0.0）

1.0.0 将插件系统升级为对标 **DSH（Cordis）** 的架构，并新增独立「插件市场」页。完整 API、组件树 schema 与市场协议详见 [`docs/PLUGIN_API.md`](docs/PLUGIN_API.md)。

- **服务与生命周期**：`ctx.provide(name, obj)` / `ctx.get(name)` / `ctx.<name>` Proxy 直达、`ctx.inject([deps], cb)` 依赖注入——依赖就绪才执行、同名服务栈式回退（栈顶注销自动回退到前一提供者）、依赖消失整组回收全部副作用并在依赖恢复后自动重新注入；支持 `ctx.effect`、清理函数返回值。
- **事件与定时器**：`ctx.on/once/off/emit/parallel/serial/bail/waterfall` 八种接口与插件事件、宿主事件统一命名空间；托管 `setTimeout` / `setInterval` 随插件停用自动清理。
- **本机网站服务 `ctx.server`**（`network.listen`）：纯异步 `QTcpServer` 自实现 HTTP/1.1 与 RFC 6455 WebSocket，默认绑定 `127.0.0.1`、端口 `0` 自动分配并生成随机令牌鉴权（`?token=` 自动下发 HttpOnly Cookie），支持同步/异步 `respond`/Promise 返回与静态目录兜底、`lan: true` 显式开放局域网。
- **高自由度底层能力**：`ctx.processes.exec` Shell 异步执行与超时终止、子进程长驻托管、`ctx.fs` 二进制/目录/压缩包扩展与 `files.fullAccess` 全盘文件访问；「插件管理」页提供**开发者完全信任模式**一键放开全部 20 项权限（关闭即恢复按勾选权限运行）。
- **声明式 UI 与页面接管**（`ui.declare` / `pages.override`）：`ctx.ui.registerPage` 以 JSON 组件树渲染侧边栏页面（安全、不执行插件动态 QML），支持 `patchNode` 定向补丁与 `appendLog` 高性能日志追加；`overridePage` 可接管内置页面（**「插件管理」页 `plugins` 永久禁止接管**），顶部常驻「恢复内置页面」横幅；支持 `instance.menu`、`mods.toolbar` 插槽与弹窗。
- **独立插件市场**：多源并发聚合（官方源优先防冒充）、离线缓存、分类/标签/精选/搜索/排序、Markdown README 详情与权限风险分色预览（普通/敏感/高危）、一键安装/更新/批量更新队列、自定义第三方源启停/删除/公钥验签与本地 `.itslpack` 导入。
- **安全与签名**：包内 `sha256` 先验，官方源用内置 Ed25519 公钥（`b0b84544…9fdf`）验签，第三方源配置公钥后强制验签，验签失败拒绝安装；本地未签名包明确提示。20 项权限安装时逐项授权，权限拒绝通知去重防刷屏；JS 回调预算与连续超时/异常熔断自动暂停后台运行，可手动恢复。

### 最小纯后台插件示例

`plugin.json`：

```json
{
  "id": "hello-ctx",
  "name": "Hello ctx",
  "version": "1.0.0",
  "author": "demo",
  "main": "main.js",
  "minAppVersion": "1.0.0",
  "permissions": ["ui.declare"]
}
```

`main.js`：

```js
module.exports = {
    inject: [],
    apply: function (ctx) {
        ctx.provide("greeter", { hi: function (n) { return "hi " + n; } });
        ctx.ui.registerPage({
            id: "main", title: "你好页", icon: "bolt",
            render: function () {
                return { type: "text", text: ctx.greeter.hi("itsl3"), size: 16, bold: true };
            }
        });
    }
};
```

打包方式：将 `plugin.json` 与 `main.js`（及子文件）放在 ZIP 根目录，压缩后改名 `.itslpack`。官方已签名上架四款插件（工作台最低要求 itsl3 v1.3.0）：

| 插件 | 版本 | 说明 |
|---|---|---|
| `easy-server` | 1.0.0 | 一键下载并启动官方原版 Vanilla 服务端（Mojang 清单 + SHA-1 校验 + eula/server.properties + Java 进程托管与实时日志控制台） |
| `jvm-tuner` | 2.1.0 | 纯后台插件：`ctx.launch.addHook` 注入 G1GC / Log4j2 参数，`ctx.storage` 本地存储，设置弹窗实时改配置 |
| `quick-launch` | 2.0.0 | 纯 JS + 声明式 UI 插件：`ctx.ui` 页面与弹窗实现一键启动/终止、切换账号、目录打开与 Mod 速管 |
| `plugin-workbench` | 1.0.0 | 插件开发工作台（纯 JS 插件）：一键模板生成、内嵌编辑保存热重载、20 项权限面板、代理 `ctx` 实时预览与报错日志、`.itslpack` 打包 + 纯 JS Ed25519 自签本地源 + 插件市场安装闭环 |

### 统一插件架构与仓库结构

自 v1.2.2 起插件只保留**一条路线**：`main.js` 导出 `apply(ctx)`（`main` 默认 `"main.js"`），界面统一经 `ctx.ui` 声明式组件树注册与局部刷新，不再加载插件自带 QML。旧的 `PluginView` / 独立 `QQmlContext` / `PluginHostApi` 兼容层已整体移除。官方插件源码位于 `plugins/src/`，签名分发包位于 `plugins/packages/`，开发模板示例见 `examples/plugins/hello-itsl3/`。

## 文档

- `docs/PLUGIN_API.md`：最新插件开发手册（DSH `ctx`、声明式 UI、命令面板、HTTP/WS 服务、20 项权限与市场协议）
- `docs/STATUS.md`：当前版本状态（v1.2.2）、历史迭代记录、下一迭代优先级与已知限制
- `docs/VERIFICATION.md`：各版本测试与实机验证记录
- `docs/DOWNLOAD_DESIGN.md`：下载引擎设计（借鉴 PCL2）
- 项目根目录外的《我的世界启动器开发文档.docx》V1.1：完整需求、实现状态与下载设计

## 数据与素材来源

- 方块分类图标与中文模组词条索引来自 [PCL2](https://github.com/Meloong-Git/PCL)（中文词条源自 MC 百科，仅提取中文名与 Modrinth / CurseForge slug 映射用于搜索增强）。