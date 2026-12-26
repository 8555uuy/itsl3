# itsl3 插件开发文档（v1.2.0）

itsl3 的插件底座对标 **DSH（Cordis）模型**（自 v1.2.0 起统一为纯 JS 单一路线，旧 QML 插件路线已移除）：每个纯 JS 插件运行在独立的 `QJSEngine` 中，通过 `apply(ctx)` 获得代理后的上下文 `ctx`。服务支持依赖注入与栈式回退，事件、定时器、子进程、HTTP/WS 服务、启动钩子与声明式界面全部绑定到当前作用域的**副作用分组**，随依赖消失或插件停用而自动回收。

## 目录

- [包结构与入口](#包结构与入口)
- [ctx 服务与生命周期](#ctx-服务与生命周期)
- [事件模型与定时器](#事件模型与定时器)
- [本机网站服务 ctx.server](#本机网站服务-ctxserver)
- [子进程与 Shell ctx.processes](#子进程与-shell-ctxprocesses)
- [网络请求 ctx.net](#网络请求-ctxnet)
- [文件系统 ctx.fs](#文件系统-ctxfs)
- [启动钩子、事件与配置](#启动钩子事件与配置)
- [实例、存储与链接 ctx.instances / ctx.storage / ctx.shell](#实例存储与链接-ctxinstances--ctxstorage--ctxshell)
- [命令系统 ctx.commands 与剪贴板](#命令系统-ctxcommands-与剪贴板)
- [自动热重载与命令面板](#自动热重载与命令面板)
- [声明式 UI 与页面接管 ctx.ui](#声明式-ui-与页面接管-ctxui)
- [AI、密钥与崩溃诊断](#ai密钥与崩溃诊断)
- [20 项权限与风险等级](#20-项权限与风险等级)
- [开发者完全信任模式](#开发者完全信任模式)
- [插件市场与签名清单协议](#插件市场与签名清单协议)
- [性能与安全边界（必读）](#性能与安全边界必读)

---

## 包结构与入口

`.itslpack` 是标准 ZIP（文件放在 ZIP 根目录或唯一一层子目录内）。

```
my-plugin/
  plugin.json          # 必需：清单
  main.js              # 必需：JS 入口（main 字段指定，默认 main.js），导出 apply(ctx)
  config.schema.json   # 可选：插件设置表单 schema
```

`plugin.json` 示例：

```json
{
  "id": "my-plugin",
  "name": "我的插件",
  "version": "1.0.0",
  "author": "you",
  "description": "示例插件",
  "icon": "bolt",
  "main": "main.js",
  "configSchema": "config.schema.json",
  "minAppVersion": "1.0.0",
  "inject": ["math"],
  "permissions": ["network.http", "ui.declare"]
}
```

- `id`：`^[a-z0-9][a-z0-9_-]{1,63}$`。
- `main`：入口 JS 的相对路径，默认 `"main.js"`，必须是包内安全的 `.js` 文件。不再支持旧的 `entry` / `Main.qml` 字段；侧边栏默认不出现插件项，需要页面时调用 `ctx.ui.registerPage` 注册声明式页面。
- `inject`：插件级声明的前置服务依赖数组。依赖未全部就绪时 `apply` **不会执行**；依赖全部出现后自动执行；任一依赖消失后自动回收 `apply` 内注册的全部副作用；依赖恢复后再次执行。

### JS 入口导出方式（三选一）

```js
// 1. CommonJS：module.exports 为函数，或 { apply, inject? } 对象
module.exports = {
    inject: ["math"],
    apply: function (ctx) { /* ... */ }
};

// 2. 全局函数
function apply(ctx) { /* ... */ }

// 3. 全局 plugin 对象：plugin.apply
```

`apply(ctx)` 可以返回一个清理函数 `return function cleanup() { ... }`，插件停用/回收时会调用（其余副作用已由 `ctx` 自动清理）。

---

## ctx 服务与生命周期

### 服务提供与消费

```js
// 提供服务（同名服务可多个提供者叠栈，最后提供者生效，注销后回退到上一个存活提供者）
ctx.provide("math", {
    add: function (a, b) { return a + b; },
    info: function () { return "basic"; }
});

// 方式 A：Proxy 属性直达（动态路由到当前栈顶提供者）
const v = ctx.math.add(1, 2);

// 方式 B：ctx.get(name) 获取服务代理
ctx.get("math").add(2, 3);

// 原生调用方式（适合显式判空）：ctx.services.provide / has / call / use
ctx.services.has("math");           // boolean
ctx.services.call("math", "add", [1, 2]); // 直接调用返回结果
const svc = ctx.services.use("math");     // 带 available 属性的代理对象
svc.available;
svc.call("add", [1, 2]);

ctx.hasService("math");             // boolean
ctx.listServices();                 // 当前已注册服务名数组
```

### 依赖注入 `ctx.inject`

```js
ctx.inject(["math", "logger"], function (ic) {
    // ic.math / ic.get("logger") 均已就绪
    ic.provide("report", { build: function () { return ic.math.info(); } });

    // 回调内注册的所有副作用（事件、定时器、子进程、网站服务、UI 视图）归入独立分组：
    // 当 "math" 或 "logger" 中任意一个消失时，仅回收本组；依赖恢复后回调重新执行。
});
// 返回值也是手动注销函数（也会随外层插件停用时回收）
```

> 注意：`ctx.provide(name, obj)` 中的函数若需要被其他插件调用，跨引擎会通过 JSON 安全数据封送，因此参数与返回值应为可 JSON 序列化的普通对象/数组/原始类型。同一插件内部直接引用调用则不受此限。

### Effect 与手动清理

- `ctx.effect(setup)`：执行 `setup()`，支持其返回清理函数并纳入当前分组回收。
- `ctx.onDispose(fn)`：注册当前插件停用时的清理回调（兼容 `raw` 接口）。
- 定时器、事件订阅、注入组、进程、`ctx.server` 监听、UI 视图默认全部自动回收，通常无需手动管理。

---

## 事件模型与定时器

插件与启动器宿主事件共用同一命名空间：宿主事件（如 `instance.launched`）与插件自定义事件都能用 `ctx.on` 监听。

| 方法 | 说明 |
|---|---|
| `ctx.on(name, fn, opts?)` | 订阅事件；返回取消订阅函数 `off()`。`opts.prepend` 为 `true` 时插入队首 |
| `ctx.once(name, fn)` | 只触发一次后自动移除 |
| `ctx.off(targetOrHandle)` | 取消订阅（传返回句柄或取消函数） |
| `ctx.emit(name, ...args)` | 同步触发监听器，忽略返回值 |
| `ctx.parallel(name, ...args)` | 并发调用全部监听器，返回 `Promise<结果数组>` |
| `ctx.serial(name, ...args)` | 按顺序逐个调用监听器，返回 `Promise<结果数组>` |
| `ctx.bail(name, ...args)` | 依次调用，跳过 `null` / `undefined`，返回第一个有效结果 |
| `ctx.waterfall(name, value)` | 中间件链：`fn(value, next)` 中调用 `next(v)` 传给下一个监听器，返回最终结果的 `Promise` |

定时器为插件托管实现（随插件停用自动清理），支持额外参数透传：

```js
const tid = setInterval(function (tag) { console.log(tag); clearInterval(tid); }, 1000, "hello");
setTimeout(function () {}, 200);
clearTimeout(tid);
```

全局辅助对象：`console.log/info/warn/error/debug`、`module.exports`、`exports`（Qt 6.4 QV4 支持 ES6 `Proxy` 与 `Promise`，**不含 `globalThis`**，需全局对象时请用 `(function(){ return this; })()`）。

---

## 本机网站服务 ctx.server

需要权限 `network.listen`（高危）。基于异步 `QTcpServer` / `QTcpSocket` 自实现 HTTP/1.1 与 RFC 6455 WebSocket，不阻塞 UI 线程。

```js
const srv = ctx.server.listen({
    id: "dashboard",          // 可选，1~64 位字母数字/._-；缺省自动生成
    port: 0,                  // 0 表示系统分配空闲端口
    host: "127.0.0.1",        // 默认 127.0.0.1；lan: true 时默认 0.0.0.0
    lan: false,               // 显式 true 开放局域网（谨慎开启）
    auth: true,               // 默认 true，开启随机令牌鉴权
    authToken: "",            // 可选自定义令牌（至少 16 位，缺省生成 40 位 hex）
    staticDir: "/abs/path",   // 可选静态目录（需在文件权限允许范围内）
    spaFallback: false,       // 静态兜底找不到文件时回退 index.html
    cors: false,              // 跨域头支持
    maxBodyMb: 32,

    onRequest: function (req, respond) {
        // req: { method, path, rawPath, query, queryString, headers, body, bodyBase64,
        //        contentType, remoteAddress, clientId, httpVersion }
        if (req.path === "/api/status") {
            return { status: 200, json: { ok: true, from: "ctx.server" } };
            // 或 { body: "text", headers: {"Content-Type": "text/plain"} } / { bodyBase64: "..." }
        }
        if (req.path === "/api/slow") {
            setTimeout(function () { respond({ status: 201, body: "done" }); }, 100);
            return; // 声明了第二个 respond 参数且未同步返回对象：等待异步 respond 回调
        }
        // 也可返回 Promise：return Promise.resolve({ json: {...} });
        return {}; // 空对象或 { passthrough: true } 交给 staticDir 静态兜底
    },

    onWebSocket: function (ev) {
        // ev.type: "open" | "message" | "close"
        // ev: { type, clientId, data?, path?, query?, remoteAddress? }
        if (ev.type === "message") ctx.server.send("dashboard", ev.clientId, "echo: " + ev.data);
    }
});
// srv: { ok: true, id, host, port, url, authUrl, token, authRequired, lan, listening, clients }
```

鉴权方式（`auth: true` 默认开启）：

- 请求头 `Authorization: Bearer <token>` 或 `X-ItsL3-Token: <token>`；
- URL 参数 `?token=<token>`：验证通过后自动下发 `Set-Cookie: itsl3_token=...; HttpOnly; SameSite=Strict`，方便网页后续 fetch 与 WebSocket 连接免带参数；
- 已下发的 `itsl3_token` Cookie。

其他方法：

- `ctx.server.onRequest(serverId, cb)` / `onWebSocket(serverId, cb)`：事后替换或补设回调。
- `ctx.server.send(serverId, clientId, text)` / `sendBinary(serverId, clientId, base64)`：向指定 WS 客户端发文本/二进制帧。
- `ctx.server.broadcast(serverId, text, excludeClientId?)`：广播文本，返回发送客户端数。
- `ctx.server.closeClient(serverId, clientId)`、`clients(serverId)`、`stop(serverId)`、`list()`、`openBrowser(serverId)`。

内部护栏：HTTP 请求体默认上限 32 MiB（1~128 可调）、单请求处理超时 20 秒返回 504、挂起响应最多 25 秒回收 responder、WebSocket 慢客户端写缓冲超 32 MiB 自动断开。插件停用或 `ctx.server.stop(id)` 立即关闭监听与全部连接。

---

## 子进程与 Shell ctx.processes

需要权限 `process.manage`（高危）。全部非阻塞运行。

### Shell 命令执行 `exec`

```js
const taskId = ctx.processes.exec("echo hello", { timeoutMs: 5000 }, function (r) {
    // r: { ok, stdout, stderr, exitCode, timedOut, durationMs }
});
// 简写：ctx.processes.exec(command, callback)
ctx.processes.cancelExec(taskId);
```

Windows 下经 `cmd.exe /c` 执行，Linux 下经 `/bin/sh -c` 执行。`timeoutMs` 有效范围为 500~600000 ms（默认 30000 ms），超时自动终止进程并回传 `timedOut: true`；用户主动 `cancelExec` 返回 `ok: false, timedOut: false`。输出缓冲各限 4 MiB，回调与任务随插件停用自动清理。

### 托管长驻进程（如游戏服务端）

- `start(options)`：`options` 支持 `id`、`program`、`args`（数组）、`cwd`、环境变量等，返回 `{ ok, pid, ... }`。
- `write(id, text)`：写入标准输入（如 `"stop\n"` 优雅停服）。
- `stop(id, graceTimeoutMs = 5000)`：先发终止请求，超时后强制结束。
- `kill(id)`：立即结束进程。
- `isRunning(id)`、`list()`、`tailLogs(id, maxLines = 300)`。
- `onOutput(processIdOrEmpty, cb)`、`onExit(processIdOrEmpty, cb)`：传空字符串订阅该插件全部进程；回调参数分别含 `id`/`text` 与 `id`/`exitCode`。

---

## 网络请求 ctx.net

需要权限 `network.http`（敏感）。

- `request(options, cb)`：`options` 含 `url`、方法、`headers`、`body`/`data`、`timeoutMs` 等。
- `get(url, options, cb)`：回调 `res` 含 `ok`、`status`、`body`、`json`（解析成功时）、`error`。
- `post(url, bodyMap, options, cb)`：发送 JSON/表单请求。
- `download(url, destPath, options, progressCb, doneCb)`：`options` 支持 `{ sha1, timeoutMs }`；下载与校验异步执行，完成后 `doneCb({ ok, error, ... })`；`destPath` 受文件路径沙箱约束（有 `files.fullAccess` 或位于插件数据目录/实例白名单内）。
- `cancel(requestId)`：取消在途请求。

---

## 文件系统 ctx.fs

默认只允许在**插件私有数据目录**与**实例目录白名单**内读写；超出范围需要权限 `files.instanceWrite` 或更高权限 `files.fullAccess`（读写本机任意文件）。

- 路径工具：`instanceDir(instanceId)` -> `{ok, path, ...}`、`pluginDataDir()` -> `string`、`javaPathFor(gameVersion)` -> `{ok, path}`。
- 文本与二进制：`readText(path)`、`writeText(path, content)`、`readBase64(path)`、`writeBase64(path, base64)`。
- 目录与文件：`listDir(path, filter?)`、`fileExists(path)`、`makeDir(path)`、`remove(path, recursive = false)`（**拒绝删除 `/`、磁盘根目录或插件数据根目录本身**）、`copy(from, to)`、`move(from, to)`、`stat(path)`。
- 压缩包：`zipEntries(zipPath)`、`readZipEntry(zipPath, entryName)`、`writeZip(zipPath, entriesMap)`。

---

## 启动钩子、事件与配置

### `ctx.launch`（权限 `launch.hook`）

```js
const h = ctx.launch.addHook(function (mc) {
    // mc: { versionId, gameVersion, instanceDir, javaPath, account: {...} }
    return {
        jvmArgs: ["-XX:+UseG1GC"],
        gameArgs: ["--demo"],
        environment: { MY_FLAG: "1" },
        cancelled: false,
        cancelReason: ""
    };
}, { priority: 20 });
ctx.launch.removeHook(h); // 插件停用时自动移除
```

钩子接入真实启动命令构建流程，**真实启动、启动命令预览与脚本导出都会执行**。抛错只跳过本次钩子不阻断游戏。

### `ctx.events` 与宿主事件

- 底层接口：`ctx.events.on(name, cb)` -> `handleId`、`off(handleId)`、`emitEvent(name, payload)`。
- 推荐统一使用 `ctx.on("instance.launched", cb)` 等 DSH 事件接口。

### `ctx.config`

- 直接属性读写：`ctx.config.myKey`、`ctx.config.myKey = 123`（也可 `ctx.config.get(key, def)` / `ctx.config.set(key, val)`）。
- `ctx.config.onChange(fn)`：监听配置变更 `fn(key, value)`。
- `ctx.config.values`：当前配置快照对象。

### 实例、存储与链接 ctx.instances / ctx.storage / ctx.shell

替代旧版 `ctx.host` 的三个职责清晰的 scope（权限逐个校验，未授权时弹出节流提示并返回空值/`false`）：

| 方法 | 所需权限 | 说明 |
|---|---|---|
| `ctx.instances.list()` | `instances.read` | 已安装实例列表（`id`/`name`/`gameVersion`/`loader`/`favorite`） |
| `ctx.instances.launch(id)` | `game.launch` | 启动指定实例 |
| `ctx.instances.isRunning(id)` / `terminate(id)` | `game.control` | 查询运行状态 / 终止游戏 |
| `ctx.instances.openFolder(id, subDir = "")` | `instances.open` | 打开实例目录或子目录 |
| `ctx.instances.mods(id)` | `mods.read` | 读取 Mod 列表 |
| `ctx.instances.setModEnabled(id, file, enabled)` / `openModsFolder(id)` | `mods.manage` | 启停 Mod / 打开 Mod 目录 |
| `ctx.instances.accounts()` / `selectAccount(id)` | `accounts.manage` | 账号列表 / 切换当前账号 |
| `ctx.instances.currentAccountName()` | `account.read` | 当前账号昵称 |
| `ctx.storage.get(key, def)` / `set(key, val)` / `remove(key)` | 无 | 插件私有 KV 持久化（单文件上限 1 MiB，键名 ≤64 字符） |
| `ctx.shell.openUrl(url)` | `shell.openUrl` | 浏览器打开 http/https 链接（其他协议拒绝） |

同时提供 `ctx.hasPermission(name)` 供插件在调用前自检权限（避免无意义触发拒绝提示）。

### 开发工具桥 `ctx.dev`（v1.3.0 新增）

供「插件开发工作台」等开发辅助类插件使用。**所有 `ctx.dev` 方法均要求调用方自身已获得 `files.fullAccess` 权限**，否则记录权限拒绝并返回失败/空值。

| 方法 | 说明 | 返回 |
|---|---|---|
| `pluginsDir()` | 返回宿主插件根目录（`<dataRoot>/plugins`） | 字符串路径 |
| `syncPermissions(id, permissions[])` | 将目标插件 `grantedPermissions` 更新为「目标 `plugin.json` 声明权限 ∩ 传入权限」，持久化到 `state.json` 后**延后到事件循环异步**停止并重启目标 JS 运行时与重扫，不会在调用方自身 JS 回调栈内销毁引擎 | `{ok, deferred, error?}` |
| `installPackage(packagePath, permissions[])` | 延后到事件循环异步调用本地包安装（解压安装到 `plugins/<id>/` 并按指定列表授予权限） | `{ok, deferred, error?}` |
| `registerMarketSource(name, url, publicKey)` | 注册本地/自定义插件市场源（`127.0.0.1` 或 `localhost` HTTP 地址允许）；同源不同公钥先替换再添加并刷新，已存在则启用并 `refresh()` | `{ok, error?}` |
| `installFromMarket(id)` | 触发市场按 id 下载并弹出原生安装预览确认窗（含 sha256 与 Ed25519 签名校验） | `{ok, error?}` |
| `openPluginsFolder()` | 在系统文件管理器打开插件根目录 | `bool` |

### 其他上下文属性

- `ctx.pluginId`、`ctx.pluginInfo`、`ctx.disposed`。

---

## 命令系统 ctx.commands 与剪贴板

### `ctx.commands`（无需额外权限）

插件之间除了 `ctx.services` 服务调用外，还可以注册用户可直接触发或通过 ID 调用的**命令**，并自动出现在启动器的「命令面板」（`Ctrl+K` / `Ctrl+Shift+P`）中供用户搜索执行。

```js
module.exports = {
    apply(ctx) {
        // 注册命令：返回 disposer 函数（也支持 ctx.onDispose / effect 分组自动回收）
        const dispose = ctx.commands.register("my-plugin.greet", (name) => {
            const who = name || "玩家";
            ctx.ui.notify("你好，" + who + "！");
            return "已问候 " + who; // 非空字符串结果会在命令面板执行后以 toast 展示
        }, { title: "向我打招呼", description: "示例插件命令（可传 name 参数）" });

        // 其他插件可通过 ctx.commands.execute(id, args) 同步调用你的命令
        const ret = ctx.commands.execute("my-plugin.greet", ["Steve"]);

        // 查看当前全局可用命令列表：[{ id, title, description, pluginId, source }]
        const list = ctx.commands.list();
    }
};
```

- `register(id, handler, options?)`：注册命令，返回 disposer 函数。`options.title` 默认取 `id`，`options.description` 显示在命令面板副标题。命令 ID 需为 1-96 位不含空白的字符串；同一 ID 全局唯一，重名会被拒绝并报脚本错误。
- `execute(id, args = [])`：同步执行指定命令（跨插件经命令中枢线程封送、5 秒回调耗时预算与熔断保护），返回处理器结果。
- `list()`：返回当前正在运行的命令列表。
- **生命周期自动回收**：插件禁用、重载或卸载时，其注册的全部命令会自动从全局中枢注销，无需手动调用 disposer。

### `ctx.clipboard`（无需额外权限）

- `ctx.clipboard.writeText(text)`：将文本写入系统剪贴板，成功返回 `true`（非 GUI 宿主环境下安全返回 `false`）。
- `ctx.clipboard.readText()`：读取系统剪贴板纯文本。
- 典型场景：一键复制开服连接地址、房间码、崩溃报告片段。

## 自动热重载与命令面板

### 源码改动自动热重载（v1.1.0 新增）

- 插件管理页提供「**源码改动自动热重载**」开关（默认开启，持久化保存在设置 `plugins/autoReload`）。
- 开启后，启动器用 `QFileSystemWatcher` 同时监听各已启用插件目录（含最多 3 层子目录，自动忽略 `.git`、`node_modules`、隐藏目录、临时文件以及 `storage`/`data`/`packages` 运行时数据目录）的**目录项变化**与**文件内容修改**。
- 保存 `main.js`、`plugin.json` 或页面文件后约 **450ms 防抖合并**，自动调用与手动「重新加载」一致的 `reloadPlugin`：销毁旧 `QJSEngine` 及全部副作用（含命令、服务、事件、端口与托管子进程），重新读取清单并启动新代码，同时刷新声明式插件页面。
- 顶部/底部「已自动重载 N 次」徽标记录本次会话累计自动热重载次数；也可通过 `pluginManager.autoReload` 与 `setAutoReload(bool)` 访问。
- 注意：如果你手动往插件目录写代码且希望重载，保持默认开启即可；若插件自身逻辑会改写安装目录内文件，建议把运行期数据写到 `ctx` 数据目录（`data/`）而非代码目录，避免触发循环热重载（或关闭该开关）。

### 命令面板（Ctrl+K）

- 快捷键 `Ctrl+K` 或 `Ctrl+Shift+P`（或点击顶栏「命令 Ctrl+K」胶囊）打开命令面板。
- 面板聚合启动器内置操作（页面跳转、打开插件目录、刷新官方市场、重载全部已启用插件）与全部插件注册的命令，支持输入过滤、上下方向键选择、`Enter` 执行、`Esc` / 右上角 `×` / 点击外部关闭。

---

## 声明式 UI 与页面接管 ctx.ui

需要权限 `ui.declare`（接管页面还需 `pages.override`）。插件只描述 JSON 组件树，**不执行插件提供的动态 QML 代码**。

### 注册侧边栏页面

```js
const handle = ctx.ui.registerPage({
    id: "main",
    title: "插件主页",
    subtitle: "副标题",
    icon: "bolt",
    group: "plugins",       // "plugins" 进入「扩展插件」分组；其他值可用对应内置分组键
    render: function (props) {
        return { type: "column", spacing: 12, children: [
            { type: "text", text: "你好", size: 15, bold: true },
            { type: "button", text: "点我", variant: "primary", onClick: function () {
                ctx.ui.notify("按钮被点击", false);
            } }
        ] };
    }
});
```

- 视图句柄 `handle` 对应的内置路由为 `ctx.ui.routeIdFor(handle)`（形如 `pui:<pluginId>:<viewKey>`），可用 `ctx.ui.navigate(routeId)` 跳转。
- 页面函数 `render` 在取树时同步执行，其组件树缓存在宿主侧；调用 `ctx.ui.update(handle)` 重新执行 `render` 并刷新界面。

### 定向更新与日志组件（高性能关键）

长驻日志/进度界面不要每次全量 `update`，使用定向方法避免重建整棵组件树：

- `patchNode(handle, key, props)`：局部更新带 `key` 节点的属性；容器节点（`column`/`row`/`card`）也支持传 `children` 数组仅替换该子树，不影响同级输入框焦点。
- `appendLog(handle, key, line, maxLines = 2000)`：向 `logView` 追加单行并自动裁剪上限。
- `setProps(handle, props)`：更新根视图属性。

### 接管内置页面与挂件插槽

- `overridePage(builtinPageId, { render })`：接管内置页面。
  - 可接管白名单：`home`、`instances`、`downloads`、`multiplayer`、`accounts`、`diagnose`、`feedback`、`tasks`、`market`、`settings`。
  - **`plugins`（插件管理页）永久禁止接管**，确保用户随时能禁用或恢复插件。
  - 被接管页面顶部始终显示「本页面当前由插件提供」横幅与「恢复内置页面」按钮。
- `registerSlot(slotName, { id, render })`：支持插槽 `instance.menu`、`mods.toolbar`。
- `openDialog(options)` / `closeDialog()`：打开/关闭插件弹窗。

### 支持的组件类型（`type`）

| type | 主要属性 | 回调字段 |
|---|---|---|
| `column` / `row` | `spacing`、`children` | — |
| `card` | `title`、`padding`、`spacing`、`children` | — |
| `tabs` | `items: [{title}]`、`children` | `onChange(index)` |
| `text` | `text`、`size`、`bold`、`tone`（`default/muted/accent/danger/success`）、`wrap` | — |
| `divider` / `spacer` | — | — |
| `badge` | `text`、`tone`（`neutral/accent/green/amber/violet/teal/danger`） | — |
| `callout` | `text`、`icon`、`tone` | — |
| `button` | `text`、`icon`、`variant`（`secondary/primary/danger/ghost`）、`compact`、`enabled` | `onClick()` |
| `input` | `value`、`placeholder`、`secret`、`enabled`、`live` | `onChange(text)`（默认失焦/完成编辑时，`live: true` 时每次输入即触发）、`onSubmit(text)`（回车） |
| `textarea` | `value`、`placeholder`、`height`、`enabled`、`live` | `onChange(text)`（默认失焦触发，`live: true` 每次输入即触发） |
| `number` | `value`、`min`、`max`、`step`、`enabled` | `onChange(value)` |
| `select` | `options`（字符串或 `{label,value}` 数组）、`value` | `onChange(value)` |
| `switch` | `label`、`checked`、`enabled` | `onChange(checked)` |
| `progress` | `value`（0~100）、`running` | — |
| `logView` | `height`、`maxLines`、`lines` | — |

通用节点属性：`key`（`patchNode`/`appendLog` 定位键）、`visible`、`fillWidth`（在 `row` 中默认 `false` 紧凑排列，在 `column` 中按类型拉伸）。

其他工具：`notify(message, isError = false)`、`navigate(pageId)`、`viewTree(handle)`（宿主内部使用）。

---

## AI、密钥与崩溃诊断

AI 底座保留给第三方插件使用（官方未做 AI 助手插件，由用户自行配置接口）：

- `ctx.ai`（权限 `ai.request`）：
  - `isEnabled()`：用户是否已在设置中启用并配置 AI 接口。
  - `chat(options, callback)`：发送对话请求，`options` 支持 `messages`、`model`、`temperature`、`stream` 等。
  - `registerTool(def)` / `unregisterTool(name)` / `listTools()`：注册插件自定义工具供 AI 调用。
  - `registerAdapter(name, adapter)` / `unregisterAdapter(name)` / `listAdapters()`。
- `ctx.secrets`（权限 `secrets.use`）：`set(name, value)`、`get(name)`、`remove(name)`、`has(name)`，使用宿主加密密钥库存储，不落明文配置。
- `ctx.crash`（权限 `crash.analyze`）：`registerAnalyzer(cb)` 注册额外崩溃分析器，游戏异常退出时参与诊断建议生成。

---

## 20 项权限与风险等级

安装插件时弹窗逐项确认（勾选与插件 `permissions` 声明取交集），`plugins.json` 详情页按风险分色展示（普通 / 敏感琥珀色 / 高危红色）。

| 权限 | 风险 | 用途 |
|---|---|---|
| `instances.read` | 普通 | 读取实例列表 |
| `game.launch` | 普通 | 启动游戏实例 |
| `account.read` | 普通 | 读取当前账号昵称（不含令牌） |
| `shell.openUrl` | 普通 | 打开外部 http/https 链接 |
| `instances.open` | 普通 | 打开实例目录/白名单子目录 |
| `mods.read` | 普通 | 读取实例 Mod 列表 |
| `crash.analyze` | 普通 | 参与崩溃诊断分析 |
| `game.control` | 敏感 | 查询与终止运行中的游戏进程 |
| `mods.manage` | 敏感 | 启停 Mod 文件、打开 Mod 目录 |
| `accounts.manage` | 敏感 | 读取账号摘要并切换当前账号 |
| `launch.hook` | 敏感 | 注册启动参数/环境变量钩子或拦截启动 |
| `network.http` | 敏感 | 发起 HTTP 请求与下载文件 |
| `ui.declare` | 普通 | 注册声明式侧边栏页面与插槽挂件 |
| `files.instanceWrite` | 敏感 | 读写实例目录文件与压缩包 |
| `secrets.use` | 敏感 | 读写插件加密密钥库 |
| `ai.request` | 敏感 | 调用 AI 模型接口（消耗 API 额度） |
| `pages.override` | 高危 | 替换内置页面（`plugins` 除外） |
| `process.manage` | 高危 | 启动/管理子进程与 Shell `exec` |
| `network.listen` | 高危 | 启动本地 HTTP/WebSocket 网站服务 |
| `files.fullAccess` | 高危 | 突破沙箱读写本机任意文件 |

权限拒绝提示有 30 秒去重防抖，避免异常插件每秒刷屏通知。

---

## 开发者完全信任模式

在「插件管理」页顶部可开启 **开发者完全信任模式**（持久化于 `settings.ini` 的 `plugins/developerMode`）：

- 开启后，所有已启用插件在原有批准权限基础上自动并集**全部 20 项已知权限**，并立即重启全部 JS 运行时使其生效，适合本地开发调试时反复调用新接口。
- 关闭后恢复按用户勾选批准的权限运行，并再次重启 JS 运行时回收多余权限。
- 该模式不等于关闭签名检查：安装包 SHA-256 与签名校验仍然生效，UI 顶部有醒目的「全部能力已放开」红色警示条。

---

## 插件市场与签名清单协议

左侧「插件市场」页支持：

- 内置官方源（`https://raw.githubusercontent.com/8555uuy/itsl3/main/plugins.json`，拉取失败自动切换镜像重试一次）；
- 自定义添加/删除/启用/停用第三方源；源地址强制 `https://`（本地调试放行 `http://127.0.0.1` 与 `http://localhost`）；
- 多源并发聚合，**官方内置源条目优先占位**防止第三方源冒充官方插件 id；离线时自动使用本地缓存 `market-cache.json`；
- 分类胶囊（开服联机/游戏增强/实用工具/界面美化/AI 扩展/开发者/其他）、精选、搜索、排序、「仅看已装」、批量更新队列；
- 详情弹窗（Markdown README + 权限风险页签）与安装权限预览弹窗；「插件管理」页集成开发者模式与本地 `.itslpack` 导入。

### 源清单 JSON 格式

```json
{
  "version": 1,
  "publicKey": "可选：源 Ed25519 公钥 hex（64 位），也可在添加源时填写",
  "plugins": [
    {
      "id": "easy-server",
      "name": "一键开服（Vanilla 原版）",
      "version": "1.0.0",
      "author": "itsl3 官方",
      "description": "……",
      "icon": "monitor",
      "minAppVersion": "1.0.0",
      "permissions": ["ui.declare", "network.http", "process.manage"],
      "category": "server",
      "tags": ["开服", "Vanilla"],
      "featured": true,
      "readme": "# 可选内联 Markdown 介绍",
      "readmeUrl": "https://…/README.md",
      "downloadUrl": "https://…/easy-server-1.0.0.itslpack",
      "sha256": "64位hex",
      "signature": "base64 Ed25519 detached 签名",
      "size": 5960
    }
  ]
}
```

验签与防篡改规则：

1. 下载完成后先校验文件 `sha256` 与清单一致，不一致直接丢弃。
2. 官方内置源条目：SHA-256 与签名匹配**内置在程序中的项目公钥**（`b0b84544…9fdf`）才标记为「官方签名」。源码维护注意：`downloadUrl` 必须使用带版本号的文件名，不要原地覆盖旧文件以避免 GitHub Raw CDN 缓存与 `plugins.json` 哈希错位。
3. 第三方源若配置了公钥（源配置或清单顶层 `publicKey`）：条目 `signature` 缺失或与文件不匹配（`signatureInvalid`）将**拒绝安装**；通过验签后插件卡片显示「源签名已验」。
4. 无公钥的第三方源或本地导入包：允许安装，但显示「未签名」琥珀色提示，由用户在权限弹窗中自行确认风险。
5. `readme` 支持内联 Markdown 文本或 HTTP(S) 地址；两者都没有时自动生成包含名称、简介、版本、作者与来源的说明页。

---

## 性能与安全边界（必读）

- **异步非阻塞架构**：HTTP/WS 服务、下载、子进程启动与 Shell `exec` 全部运行在 Qt 事件循环上；已移除 `waitForStarted` 之类的阻塞等待，主界面保持流畅。
- **回调预算与熔断**：插件 JS 回调设有预算（启动钩子 500ms、普通回调 2000ms）。连续超时 ≥3 次或连续异常 ≥5 次触发熔断，自动暂停该插件后台运行（保留启用开关状态，可在「插件管理」点击「重新加载/恢复运行」）。
- **同进程 JS 的如实边界**：1.0.0 的 `QJSEngine` 与启动器同进程运行，Qt 6.4 **不支持抢占式硬中断正在执行的纯同步 JS 死循环**。超时计时器能拦截超时后的结果并累计熔断，但若插件写出无限 `while(true){}` 会卡住主线程。开发者请保证回调短小，重型计算外移到 `ctx.processes.exec` 子进程或 `ctx.server` 异步事件处理中执行。
- **「插件管理」页永不被接管**、根目录删除被禁止、默认仅绑定 `127.0.0.1` 并强制令牌鉴权，是保障用户可恢复性的底线设计。
