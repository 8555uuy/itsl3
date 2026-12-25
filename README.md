# itsl3

itsl3 是一个全新自研的 Windows Minecraft: Java Edition 启动器（另提供 Linux x86_64 便携包）。当前最新版本为 **v0.5.1**（2026-12-25 发布），技术栈为 C++17、Qt 6、QML、CMake。

- GitHub 仓库：<https://github.com/8555uuy/itsl3>
- 最新版本发布页：<https://github.com/8555uuy/itsl3/releases/tag/v0.5.1>
- Windows x64 下载：<https://github.com/8555uuy/itsl3/releases/download/v0.5.1/itsl3-0.5.1-win64.zip>（解压后运行 `itsl3.exe`）
- Linux x86_64 下载：<https://github.com/8555uuy/itsl3/releases/download/v0.5.1/itsl3-0.5.1-linux64.tar.gz>（解压后运行 `./itsl3/itsl3.sh`）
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

官方插件生态继续扩充（当前已上架 `quick-launch` 与 `jvm-tuner` 两款官方签名插件）；插件嵌入宿主页面挂件、Sidecar 独立后台进程插件与更严格的沙箱隔离；NeoForge 整合包与 Quilt 启动实测；首页资讯；远古版本（1.6 以前）资源迁移；OptiFine 在线安装。光影安装后需要在实例中安装 Iris 或 OptiFine 才能生效。更新包与官方插件包均已支持 SHA-256 与 Ed25519 数字签名校验。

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
  "version": "0.5.1",
  "tag": "v0.5.1",
  "publishedAt": "2026-12-25",
  "notes": "更新说明",
  "pageUrl": "https://github.com/8555uuy/itsl3/releases/tag/v0.5.1",
  "downloadUrl": "https://github.com/8555uuy/itsl3/releases/download/v0.5.1/itsl3-0.5.1-win64.zip",
  "sha256": "589f8cda3518f261ca8d466241c1cf81edac73d924198f7547075d21324dc802",
  "signature": "安装包文件内容的 Ed25519 detached 签名（base64，64 字节签名）",
  "size": 45101892,
  "mandatory": false
}
```

发布流程：交叉编译或 Windows 本机编译 → 打包 `itsl3-<版本>-win64.zip`（顶层目录 `itsl3-win64/`）→ 在 GitHub 创建 Release 并上传 → 计算 `sha256sum` 并用发布私钥对安装包原始字节做 Ed25519 签名 → 更新 `update.json` 推送。启动器会下载安装包、校验 SHA-256 与 Ed25519 签名（公钥内置在程序中）、解压覆盖程序目录并重启；程序目录不可写（例如装在 `Program Files`）时会改为打开发布页。


## 插件系统（QML 声明式插件）

启动器支持安装 `.itslpack` 插件包（本质是标准 ZIP）：左侧「插件」页可导入本地包、从官方 `plugins.json` 源下载、启停、卸载，并为每个启用的插件在侧边栏生成 `plugin:<id>` 页面。

- 插件入口通过独立 `QQmlContext` 加载，**不直接暴露 `backend`**；只提供 `host`（受控宿主接口）、`pluginInfo`（插件信息与运行态字段）与 `appTheme`（当前主题色板对象，含 `dark / accent / background / surface / surfaceAlt / field / text / secondaryText / mutedText / border / danger / success / warning` 等属性）。
- 权限声明在包内 `plugin.json` 中（共 10 项，见下表），安装前弹窗逐项确认；`host` 内部逐方法校验用户批准的权限。
- 官方插件由 `plugins.json` 提供 SHA-256 与 Ed25519 签名（复用更新签名的项目公钥），本地导入插件标记为「未签名」并提示风险。
- QML 插件不是沙箱，加载/运行期失败会显示熔断卡片（重试/停用）；示例插件见 `examples/plugins/hello-itsl3/`。

`plugin.json` 字段示例：

```json
{
  "id": "hello-itsl3",
  "name": "示例面板",
  "version": "1.0.0",
  "author": "itsl3",
  "description": "演示插件",
  "subtitle": "侧边栏/顶栏副标题",
  "icon": "sparkle",
  "entry": "Main.qml",
  "minAppVersion": "0.4.0",
  "permissions": ["instances.read", "game.launch", "account.read", "shell.openUrl"]
}
```

打包方式：将 `plugin.json` 与 `Main.qml`（及插件自带子文件/子目录）放在 ZIP 根目录（或唯一的一层子目录内），压缩后扩展名改为 `.itslpack` 即可。

- 官方插件已上架：`quick-launch`（快捷启动面板）与 `jvm-tuner`（JVM 参数调优助手，演示启动钩子），源码在 `examples/plugins/` 下。

### 权限与 `host` 方法一览（0.5.1+）

| 权限名 | 允许调用的 `host` 方法 | 说明 |
|---|---|---|
| `instances.read` | `getInstances()` | 返回实例 `id / name / gameVersion / loader / favorite` |
| `game.launch` | `launchInstance(id)` | 启动指定实例 |
| `account.read` | `currentAccountName()` | 当前账号昵称（不含令牌） |
| `shell.openUrl` | `openUrl(url)` | 打开外部链接（仅限 http/https） |
| `game.control` | `isInstanceRunning(id)`、`terminateInstance(id)` | 查询运行状态、终止指定实例游戏进程 |
| `instances.open` | `openInstanceFolder(id)`、`openInstanceSubDir(id, sub)` | 打开实例目录或白名单一级子目录（saves、mods、screenshots 等） |
| `mods.read` | `getMods(instanceId)` | 返回 Mod 列表（含 `file`、`name`、`version`、`enabled`、`loader` 等） |
| `mods.manage` | `setModEnabled(id, file, enabled)`、`openModsFolder(id)` | 启用/禁用指定 Mod 文件、打开 Mod 目录 |
| `accounts.manage` | `getAccounts()`、`selectAccount(id)` | 读取 `{id, name, type, current}`（绝不含 token）并切换当前账号 |
| `launch.hook` | `registerLaunchHook(fn)`、`unregisterLaunchHook()`、`hasLaunchHook()` | 注册/注销启动钩子 |

无权限要求的 `host` 方法：`hasPermission(name)`、`getStorage(key, fallback)` / `setStorage(key, value)`（单插件独立 JSON 存储，上限 1 MiB）、`notify(message)`、`navigate(pageId)`。

### 启动钩子（`launch.hook`，0.5.1+）

```js
host.registerLaunchHook(function(ctx) {
    // ctx: { versionId, gameVersion, instanceDir, javaPath, account: { id, name, type, uuid } }
    return {
        jvmArgs: ["-XX:+UseG1GC"],              // 插入到 mainClass 之前
        gameArgs: ["--demo"],                   // 追加到游戏参数末尾
        environment: { "MY_FLAG": "1" },        // 进程环境变量（真实启动时注入）
        cancelled: false,                       // 设为 true 并填 cancelReason 可拦截本次启动
        cancelReason: ""
    };
});
// 注销：host.unregisterLaunchHook()；重复调用 registerLaunchHook 会覆盖同插件旧钩子
```

钩子接入在 `GameLauncher::buildCommand`，因此**真实启动、命令预览与导出脚本都会执行钩子**。JS 回调抛错不会中断游戏启动，只会弹通知并跳过本次钩子；返回非对象或 `{}` 表示不做修改。启用的插件页面在启动器内常驻（无需停留在插件页），**禁用、卸载或覆盖安装插件会立即注销其钩子并销毁 `host`**。

### 官方插件源与打包

官方 `plugins.json`（仓库根目录，当前含 `quick-launch` 1.0.1 与 `jvm-tuner` 1.0.1）结构：

```json
{
  "version": 1,
  "plugins": [
    {
      "id": "jvm-tuner",
      "name": "JVM 参数调优助手",
      "version": "1.0.1",
      "author": "itsl3 官方",
      "description": "通过启动钩子注入 GC 调优预设……",
      "icon": "gauge",
      "minAppVersion": "0.5.1",
      "permissions": ["launch.hook", "instances.read"],
      "downloadUrl": "https://raw.githubusercontent.com/8555uuy/itsl3/main/plugins/packages/jvm-tuner-1.0.1.itslpack",
      "sha256": "fe4d31118ba9cf1103a40b52943a58384cac091180a5b9ea3e6421002b4f8999",
      "signature": "安装包原始字节的 Ed25519 detached 签名 base64",
      "size": 3213
    }
  ]
}
```

`downloadUrl` 必须为 HTTPS；启动器下载后核对 `sha256` 并用内置公钥验 `signature`，通过后再按包内 `plugin.json` 的 `permissions` 弹窗请求用户授权。安装包放在仓库 `plugins/packages/` 下。**维护注意**：GitHub Raw 有约 5 分钟 CDN 缓存，`downloadUrl` 必须使用带版本号的文件名（如 `xxx-1.0.1.itslpack`），每次发布递增版本号、不原地覆盖旧文件，且根目录 `plugins.json` 需一并提交，避免缓存导致装到旧包或哈希不匹配。

### 插件当前边界（截至 0.5.1）

- 支持：声明式 QML 页面、受控 `host` 接口（实例查询/启动/终止、目录打开、Mod 查询与启停、账号列表与切换、本地 KV 存储、通知与页面跳转）、启动参数/环境变量钩子与启动取消、官方签名源一键安装。
- 暂不支持：通过 `host` 在线搜索/下载安装 Mod 或整合包、安装新版本或执行文件修复（可 `openUrl` 引导或跳转内置页面）；往启动器现有页面内部嵌入插件挂件；Sidecar 独立进程插件；严格安全沙箱（QML 插件与启动器同进程运行，请勿安装来源不明的本地包）。

## 文档

- `docs/STATUS.md`：当前版本状态（v0.5.1）、历史迭代记录、下一迭代优先级与已知限制
- `docs/VERIFICATION.md`：各版本验证记录（含 v0.5.1 测试与插件端到端验证）
- `docs/DOWNLOAD_DESIGN.md`：下载引擎设计（借鉴 PCL2）
- 项目根目录外的《我的世界启动器开发文档.docx》V1.1：完整需求、实现状态与下载设计

## 数据与素材来源

- 方块分类图标与中文模组词条索引来自 [PCL2](https://github.com/Meloong-Git/PCL)（中文词条源自 MC 百科，仅提取中文名与 Modrinth / CurseForge slug 映射用于搜索增强）。