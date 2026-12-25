// easy-server 1.0 —— Vanilla 一键开服官方插件
// 服务端文件保存在插件私有数据目录 <dataDir>/servers/<profileId>/，卸载插件时随数据目录一并清理。
// 所有网络下载、子进程与界面注册均通过 ctx 托管，插件停用时自动回收。

var DEFAULT_MANIFEST_URL = "https://piston-meta.mojang.com/mc/game/version_manifest_v2.json";
var MAX_PROFILES = 8;

function apply(ctx) {
    var dataDir = ctx.fs.pluginDataDir();
    var profilesFile = dataDir + "/profiles.json";
    var profiles = loadProfiles(profilesFile);
    var selectedId = profiles.length > 0 ? profiles[0].id : "default";
    var pageHandle = "";
    var cmdDrafts = {};
    var state = {}; // profileId -> { running, downloading, progress, status }

    function stOf(id) {
        if (!state[id]) state[id] = { running: false, downloading: false, progress: 0, status: "未运行" };
        return state[id];
    }

    function defaultProfile(id) {
        return {
            id: id,
            name: "原版服 " + (profiles.length + 1),
            version: String(ctx.config.get("defaultVersion", "1.21.1") || "1.21.1"),
            port: 25565 + (profiles.length % 50),
            memoryMb: Number(ctx.config.get("defaultMemoryMb", 2048)) || 2048,
            motd: "itsl3 Vanilla Server"
        };
    }

    function serverDir(p) {
        return dataDir + "/servers/" + p.id;
    }

    function saveProfiles() {
        ctx.fs.writeText(profilesFile, JSON.stringify(profiles, null, 2));
    }

    function loadProfiles(path) {
        var res = ctx.fs.readText(path);
        if (res.ok && res.text) {
            try {
                var list = JSON.parse(res.text);
                if (Array.isArray(list) && list.length > 0) return list.filter(function (p) { return p && p.id && p.version; });
            } catch (e) {}
        }
        return [];
    }

    function findProfile(id) {
        for (var i = 0; i < profiles.length; ++i) if (profiles[i].id === id) return profiles[i];
        return null;
    }

    function refresh() {
        if (pageHandle) ctx.ui.update(pageHandle);
    }

    function patchDl(id) {
        if (!pageHandle) return;
        var s = stOf(id);
        ctx.ui.patchNode(pageHandle, "dl-progress-" + id, { value: s.progress, running: s.downloading });
        ctx.ui.patchNode(pageHandle, "dl-text-" + id, { text: s.status });
    }

    function appendProfileLog(profileId, text) {
        if (pageHandle) ctx.ui.appendLog(pageHandle, "log-" + profileId, text, 1500);
    }

    // 合并修改 server.properties 指定键，保留其余已有设置与注释
    function updateProperties(text, kv) {
        var lines = String(text || "").split(/\r?\n/);
        var done = {};
        var out = lines.map(function (line) {
            var t = line.trim();
            if (!t || t.charAt(0) === "#") return line;
            var eq = line.indexOf("=");
            if (eq <= 0) return line;
            var key = line.substring(0, eq).trim();
            if (Object.prototype.hasOwnProperty.call(kv, key)) {
                done[key] = true;
                return key + "=" + String(kv[key]);
            }
            return line;
        });
        Object.keys(kv).forEach(function (k) {
            if (!done[k]) out.push(k + "=" + String(kv[k]));
        });
        while (out.length && out[out.length - 1] === "") out.pop();
        return out.join("\n") + "\n";
    }

    function fetchJson(url, cb) {
        ctx.net.get(url, { timeoutMs: 30000, headers: { "User-Agent": "itsl3-easy-server/1.0" } }, function (res) {
            if (res.ok && res.json) cb(null, res.json);
            else cb(res.error || ("HTTP " + (res.status || 0) + " 返回非 JSON"));
        });
    }

    function downloadServer(p, autoStart) {
        var s = stOf(p.id);
        if (s.downloading) {
            ctx.ui.notify("该服务端正在下载中", true);
            return;
        }
        s.downloading = true;
        s.progress = 0;
        s.status = "正在查询 Mojang 版本清单…";
        patchDl(p.id);

        fetchJson(DEFAULT_MANIFEST_URL, function (err, manifest) {
            if (err) return finishDownload(p, false, "获取版本清单失败：" + err);
            var entry = null;
            var versions = manifest.versions || [];
            for (var i = 0; i < versions.length; ++i) {
                if (versions[i].id === p.version) { entry = versions[i]; break; }
            }
            if (!entry) {
                return finishDownload(p, false, "Mojang 版本清单中找不到版本：" + p.version + "（请检查版本号拼写）");
            }
            s.status = "正在读取服务端下载信息…";
            patchDl(p.id);
            fetchJson(entry.url, function (err2, verJson) {
                if (err2) return finishDownload(p, false, "读取版本详情失败：" + err2);
                var serverDl = verJson.downloads && verJson.downloads.server;
                if (!serverDl || !serverDl.url) {
                    return finishDownload(p, false, "版本 " + p.version + " 没有官方 Vanilla 服务端下载项");
                }
                var jarPath = serverDir(p) + "/server.jar";
                var versionUrl = serverDl.url;
                var sha1 = serverDl.sha1 || "";
                ctx.net.download(versionUrl, jarPath, { sha1: sha1, timeoutMs: 900000 },
                    function (received, total) {
                        if (total > 0) s.progress = Math.min(100, Math.floor(received * 100 / total));
                        else s.progress = 0;
                        s.status = total > 0 ? ("下载 server.jar：" + s.progress + "%") : "下载 server.jar 中…";
                        patchDl(p.id);
                    },
                    function (res) {
                        if (!res.ok) return finishDownload(p, false, "下载 server.jar 失败：" + (res.error || "未知错误"));
                        s.progress = 100;
                        finishDownload(p, true, "server.jar 已就绪并通过 SHA-1 校验（" + p.version + "）");
                        if (autoStart) startServer(p);
                    });
            });
        });
    }

    function finishDownload(p, ok, msg) {
        var s = stOf(p.id);
        s.downloading = false;
        s.status = msg;
        if (ok) s.progress = 100;
        patchDl(p.id);
        refresh();
        ctx.ui.notify((ok ? "「" : "下载未完成「") + p.name + "」：" + msg, !ok);
    }

    function startServer(p) {
        var s = stOf(p.id);
        if (s.running) {
            ctx.ui.notify("服务端已在运行中", true);
            return;
        }
        var dir = serverDir(p);
        var javaRes = ctx.fs.javaPathFor(p.version);
        if (!javaRes.ok) {
            ctx.ui.notify("未找到匹配的 Java：" + javaRes.error + "（请先在设置页安装/配置 Java）", true);
            return;
        }
        ctx.fs.writeText(dir + "/eula.txt",
            "# 由 itsl3 一键开服生成。启动服务端即表示你同意 Mojang 最终用户许可协议：https://aka.ms/MinecraftEULA\neula=true\n");
        var prevProps = ctx.fs.readText(dir + "/server.properties");
        ctx.fs.writeText(dir + "/server.properties", updateProperties(prevProps.ok ? prevProps.text : "", {
            "server-port": String(p.port),
            "online-mode": ctx.config.get("onlineMode", true) ? "true" : "false",
            "motd": String(p.motd || "itsl3 Vanilla Server"),
            "view-distance": "8"
        }));
        var mem = Math.max(512, Math.min(32768, Number(p.memoryMb) || 2048));
        var procId = "esrv-" + p.id;
        var r = ctx.processes.start({
            id: procId,
            program: javaRes.path,
            args: ["-Xmx" + mem + "M", "-Xms" + Math.min(mem, 1024) + "M", "-jar", "server.jar", "nogui"],
            cwd: dir
        });
        if (!r.ok) {
            ctx.ui.notify("启动服务端失败：" + r.error, true);
            return;
        }
        s.running = true;
        s.status = "服务端运行中（PID " + r.pid + "）· 端口 " + p.port;
        appendProfileLog(p.id, "===== itsl3 启动 Vanilla 服务端 " + p.version + " =====");
        refresh();
    }

    function ensureAndStart(p) {
        var jarPath = serverDir(p) + "/server.jar";
        if (ctx.fs.fileExists(jarPath)) {
            startServer(p);
        } else {
            ctx.ui.notify("本地尚无 server.jar，先自动下载原版服务端，完成后自动开服…", false);
            downloadServer(p, true);
        }
    }

    ctx.processes.onOutput("", function (info) {
        if (!info || typeof info.id !== "string" || info.id.indexOf("esrv-") !== 0) return;
        var pid = info.id.substring(5);
        appendProfileLog(pid, String(info.text || ""));
    });

    ctx.processes.onExit("", function (ev) {
        if (!ev || typeof ev.id !== "string" || ev.id.indexOf("esrv-") !== 0) return;
        var pid = ev.id.substring(5);
        var s = stOf(pid);
        s.running = false;
        s.status = "已退出（退出码 " + ev.exitCode + "）";
        appendProfileLog(pid, "===== 服务端进程退出，退出码 " + ev.exitCode + " =====");
        refresh();
    });

    // 初始默认配置
    if (profiles.length === 0) {
        var first = defaultProfile("default");
        first.name = "我的原版服";
        first.port = 25565;
        profiles.push(first);
        selectedId = first.id;
        saveProfiles();
    }

    function renderCard(p) {
        var s = stOf(p.id);
        var isSel = p.id === selectedId;
        var logLines = pageHandle && p.id === selectedId ? ctx.processes.tailLogs("esrv-" + p.id, 120) : [];
        var kids = [
            { type: "row", spacing: 8, children: [
                { type: "text", text: p.name, size: 14, bold: true },
                { type: "badge", text: "Vanilla " + p.version, tone: "accent" },
                { type: "badge", text: s.running ? "运行中" : "未运行", tone: s.running ? "green" : "neutral" },
                { type: "text", text: "端口 " + p.port, tone: "muted", size: 12 }
            ] }
        ];

        if (isSel) {
            kids.push({ type: "row", spacing: 10, children: [
                { type: "text", text: "版本", size: 12, tone: "muted" },
                { type: "input", key: "ver-input-" + p.id, value: p.version, fillWidth: false, placeholder: "如 1.21.1",
                  onChange: function (v) { p.version = String(v || "").trim(); saveProfiles(); refresh(); } },
                { type: "text", text: "端口", size: 12, tone: "muted" },
                { type: "number", value: p.port, min: 1024, max: 65535,
                  onChange: function (v) { p.port = Number(v); saveProfiles(); refresh(); } },
                { type: "text", text: "内存(MB)", size: 12, tone: "muted" },
                { type: "number", value: p.memoryMb, min: 512, max: 32768, step: 512,
                  onChange: function (v) { p.memoryMb = Number(v); saveProfiles(); refresh(); } }
            ] });
            kids.push({ type: "row", spacing: 8, children: [
                { type: "text", text: "MOTD", size: 12, tone: "muted" },
                { type: "input", key: "motd-" + p.id, value: p.motd, placeholder: "服务器列表显示名称",
                  onChange: function (v) { p.motd = String(v || ""); saveProfiles(); } }
            ] });
            kids.push({ type: "row", spacing: 8, children: [
                { type: "button", text: s.downloading ? "下载中…" : "下载/更新核心", icon: "download", compact: true,
                  enabled: !s.downloading, onClick: function () { downloadServer(p, false); } },
                { type: "button", text: "一键开服", icon: "play", variant: "primary", compact: true,
                  enabled: !s.running, onClick: function () { ensureAndStart(p); } },
                { type: "button", text: "发送 stop 停止", icon: "square", compact: true, enabled: s.running,
                  onClick: function () { ctx.processes.write("esrv-" + p.id, "stop\n"); } },
                { type: "button", text: "强制结束", icon: "close", variant: "danger", compact: true, enabled: s.running,
                  onClick: function () { ctx.processes.kill("esrv-" + p.id); } }
            ] });
            kids.push({ type: "progress", key: "dl-progress-" + p.id, value: s.progress, running: s.downloading });
            kids.push({ type: "text", key: "dl-text-" + p.id, text: s.status, size: 12, tone: "muted" });
            kids.push({ type: "logView", key: "log-" + p.id, height: 260, maxLines: 1500, lines: logLines });
            kids.push({ type: "row", spacing: 8, children: [
                { type: "input", key: "cmd-" + p.id, value: cmdDrafts[p.id] || "", placeholder: "输入服务端控制台命令（如 op 玩家名、time set day）",
                  onChange: function (v) { cmdDrafts[p.id] = String(v || ""); },
                  onSubmit: function (v) { sendCmd(p, v); } },
                { type: "button", text: "发送命令", icon: "terminal", compact: true, enabled: s.running,
                  onClick: function () { sendCmd(p, cmdDrafts[p.id]); } }
            ] });
        } else {
            kids.push({ type: "button", text: "切换到该服务端", compact: true, onClick: function () {
                selectedId = p.id;
                refresh();
            } });
        }
        return { type: "card", key: "card-" + p.id, children: kids };
    }

    function sendCmd(p, v) {
        var cmd = String(v || "").trim();
        if (!cmd) return;
        ctx.processes.write("esrv-" + p.id, cmd + "\n");
        appendProfileLog(p.id, "> " + cmd);
        cmdDrafts[p.id] = "";
        ctx.ui.patchNode(pageHandle, "cmd-" + p.id, { value: "" });
    }

    pageHandle = ctx.ui.registerPage({
        id: "main",
        title: "一键开服",
        subtitle: "官方 Vanilla 服务端下载与运行 · 自动 SHA-1 校验",
        icon: "monitor",
        group: "plugins",
        render: function () {
            var topKids = [
                { type: "text", text: "一键启动 Minecraft 官方原版服务端", size: 15, bold: true },
                { type: "callout", tone: "info", icon: "info",
                  text: "服务端文件保存在插件私有目录（不污染实例）。点击启动会自动写入 eula.txt（即表示同意 Mojang EULA）。正版验证默认开启，可在插件设置中修改默认值。" }
            ];
            var cards = [];
            for (var i = 0; i < profiles.length; ++i) cards.push(renderCard(profiles[i]));
            topKids.push({ type: "row", spacing: 8, children: [
                { type: "button", text: "新增服务端配置", icon: "plus", compact: true,
                  enabled: profiles.length < MAX_PROFILES,
                  onClick: function () {
                      if (profiles.length >= MAX_PROFILES) return;
                      var np = defaultProfile("srv" + (Date.now() % 100000));
                      np.port = 25565 + profiles.length;
                      profiles.push(np);
                      selectedId = np.id;
                      saveProfiles();
                      refresh();
                  } },
                { type: "button", text: "删除当前服务端配置（不删存档）", icon: "trash", compact: true, variant: "ghost",
                  enabled: profiles.length > 1,
                  onClick: function () {
                      var next = [];
                      for (var k = 0; k < profiles.length; ++k) if (profiles[k].id !== selectedId) next.push(profiles[k]);
                      profiles = next;
                      if (profiles.length > 0) selectedId = profiles[0].id;
                      saveProfiles();
                      refresh();
                  } }
            ] });
            for (var j = 0; j < cards.length; ++j) topKids.push(cards[j]);
            return { type: "column", spacing: 12, children: topKids };
        }
    });

    return function cleanup() {
        pageHandle = "";
    };
}
