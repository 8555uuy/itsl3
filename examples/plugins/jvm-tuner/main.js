// jvm-tuner 2.0 —— 纯后台 JS 插件：无 Main.qml、无侧边栏入口
// 所有通过 ctx 注册的钩子、事件监听与清理回调都会在停用/卸载/重载插件时自动回收。

function splitTokens(text) {
    return String(text || "").split(/[\s\n\r]+/).filter(function (s) {
        return s.trim().length > 0;
    }).map(function (s) {
        return s.trim();
    });
}

function parseEnv(text) {
    var out = {};
    String(text || "").split(/\r?\n/).forEach(function (line) {
        var t = line.trim();
        if (!t || t.charAt(0) === "#") return;
        var eq = t.indexOf("=");
        if (eq > 0) out[t.substring(0, eq).trim()] = t.substring(eq + 1).trim();
    });
    return out;
}

function apply(ctx) {
    // 注册启动钩子：由 ctx.launch 托管（自动分配独立 hookId，支持多条钩子并存）
    var hookHandle = ctx.launch.addHook(function (mc) {
        if (!ctx.config.get("enabled", true)) return {};

        var onlyId = String(ctx.config.get("onlyInstanceId", "") || "").trim();
        if (onlyId && mc.versionId !== onlyId) return {};

        var jvm = [];
        if (ctx.config.get("useG1Preset", true)) {
            jvm.push("-XX:+UseG1GC");
            // 实验性 G1 参数必须由 UnlockExperimentalVMOptions 前置解锁，不能放到 customJvm 末尾
            jvm.push("-XX:+UnlockExperimentalVMOptions");
            jvm.push("-XX:MaxGCPauseMillis=" + Number(ctx.config.get("maxPauseMs", 100)));
            jvm.push("-XX:G1NewSizePercent=20");
            jvm.push("-XX:G1MaxNewSizePercent=40");
        }
        if (ctx.config.get("useLog4jGuard", true)) {
            jvm.push("-Dlog4j2.formatMsgNoLookups=true");
        }
        jvm = jvm.concat(splitTokens(ctx.config.get("customJvm", "")));

        if (ctx.config.get("notifyOnLaunch", false)) {
            ctx.ui.notify("JVM 调优已注入「" + mc.versionId + "」（" + jvm.length + " 条参数）", false);
        }

        return {
            jvmArgs: jvm,
            gameArgs: splitTokens(ctx.config.get("customGame", "")),
            environment: parseEnv(ctx.config.get("customEnv", ""))
        };
    }, { priority: 20 });

    // 事件总线示范：监听启动事件并记录最近一次启动实例（设置可在插件详情查看/修改）
    ctx.events.on("instance.launched", function (ev) {
        ctx.host.setStorage("lastLaunchedInstance", ev.instanceId || "");
    });

    // 配置变更回调示范：关闭启用开关时给出轻提示
    ctx.config.onChange(function (key, value) {
        if (key === "enabled" && value === false) {
            ctx.ui.notify("JVM 参数注入已临时关闭（插件仍在后台运行）", false);
        }
    });

    // 可选：apply 返回一个清理函数，Cordis 风格——插件停用时同样会被调用
    return function cleanup() {
        // 钩子、事件、config 监听已由 ctx 自动清理，这里只清理自定义计数缓存即可
    };
}
