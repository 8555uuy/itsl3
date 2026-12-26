// 快捷启动面板（新插件路线：apply(ctx) + ctx.ui 声明式组件树）
function apply(ctx) {
    var allInstances = [];
    var accounts = [];
    var search = "";
    var runningMap = {};
    var runningSignature = "";
    var pageHandle = "";
    var modDialogHandle = "";
    var modInstance = null;
    var modList = [];

    function can(perm) {
        return ctx.hasPermission(perm);
    }

    function readInstances() {
        allInstances = can("instances.read") ? ctx.instances.list() : [];
        refreshRunningMap();
    }

    function refreshRunningMap() {
        var next = {};
        if (can("game.control")) {
            for (var i = 0; i < allInstances.length; ++i) {
                var id = String(allInstances[i].id || "");
                if (id && ctx.instances.isRunning(id)) next[id] = true;
            }
        }
        runningMap = next;
        runningSignature = JSON.stringify(next);
    }

    function readAccounts() {
        accounts = can("accounts.manage") ? ctx.instances.accounts() : [];
    }

    function refreshAll() {
        readInstances();
        readAccounts();
    }

    function filteredInstances() {
        var q = search.toLowerCase().replace(/^\s+|\s+$/g, "");
        var fav = [], normal = [];
        for (var i = 0; i < allInstances.length; ++i) {
            var it = allInstances[i];
            var name = String(it.name || it.id || "");
            var ver = String(it.gameVersion || "");
            if (q && name.toLowerCase().indexOf(q) < 0 && ver.toLowerCase().indexOf(q) < 0) continue;
            if (it.favorite) fav.push(it); else normal.push(it);
        }
        return fav.concat(normal);
    }

    function buildInstanceCards() {
        var list = filteredInstances();
        if (list.length === 0) {
            return [{
                type: "card",
                children: [{
                    type: "text",
                    text: allInstances.length === 0 ? "暂无已安装实例（可在实例页下载游戏）" : "没有匹配的实例",
                    tone: "muted"
                }]
            }];
        }
        var cards = [];
        for (var i = 0; i < list.length; ++i) {
            (function (it) {
                var id = String(it.id || "");
                var name = (it.favorite ? "★ " : "") + String(it.name || id);
                var loader = it.loader && String(it.loader).length > 0 ? String(it.loader) : "原版";
                var running = !!runningMap[id];
                var rowChildren = [
                    { type: "text", text: name, size: 15, bold: true, wrap: false }
                ];
                if (running) rowChildren.push({ type: "badge", text: "运行中", tone: "green" });
                rowChildren.push({
                    type: "text",
                    text: String(it.gameVersion || "") + " · " + loader,
                    tone: "muted",
                    size: 12,
                    wrap: false
                });
                rowChildren.push({
                    type: "button",
                    text: running ? "终止游戏" : "启动",
                    variant: running ? "danger" : "primary",
                    compact: true,
                    onClick: function () {
                        if (running) ctx.instances.terminate(id); else ctx.instances.launch(id);
                        setTimeout(function () { readInstances(); refreshList(); }, 600);
                    }
                });
                rowChildren.push({
                    type: "button",
                    text: "目录",
                    compact: true,
                    onClick: function () { ctx.instances.openFolder(id); }
                });
                rowChildren.push({
                    type: "button",
                    text: "Mod",
                    compact: true,
                    onClick: function () { openModDialog(it); }
                });
                cards.push({ type: "card", children: [{ type: "row", spacing: 12, children: rowChildren }] });
            })(list[i]);
        }
        return cards;
    }

    function refreshList() {
        if (!pageHandle) return;
        ctx.ui.patchNode(pageHandle, "inst-count", { text: "共 " + allInstances.length + " 个实例" });
        ctx.ui.patchNode(pageHandle, "instance-list", { children: buildInstanceCards() });
    }

    function accountOptions() {
        var opts = [];
        for (var i = 0; i < accounts.length; ++i) {
            var a = accounts[i];
            var t = a.type === "microsoft" ? "微软正版" : (a.type === "external" ? "外置登录" : "离线");
            opts.push({
                label: String(a.name || "") + "（" + t + "）" + (a.current ? " ✓" : ""),
                value: String(a.id || "")
            });
        }
        return opts;
    }

    function currentAccountId() {
        for (var i = 0; i < accounts.length; ++i) {
            if (accounts[i].current) return String(accounts[i].id || "");
        }
        return accounts.length > 0 ? String(accounts[0].id || "") : "";
    }

    function buildPageTree() {
        var searchRow = [{
            type: "input",
            key: "search-input",
            value: search,
            live: true,
            placeholder: "搜索实例名称或版本…",
            onChange: function (val) {
                search = String(val || "");
                refreshList();
            }
        }];
        if (accounts.length > 0) {
            searchRow.push({ type: "text", text: "账号", tone: "muted", size: 12, wrap: false });
            searchRow.push({
                type: "select",
                value: currentAccountId(),
                options: accountOptions(),
                onChange: function (val) {
                    ctx.instances.selectAccount(String(val || ""));
                    refreshAll();
                    ctx.ui.update(pageHandle);
                }
            });
        }
        return {
            type: "column",
            spacing: 14,
            children: [
                {
                    type: "card",
                    spacing: 12,
                    children: [
                        {
                            type: "row",
                            spacing: 12,
                            children: [
                                { type: "text", text: "快捷启动面板", size: 18, bold: true, wrap: false },
                                { type: "text", key: "inst-count", text: "共 " + allInstances.length + " 个实例", tone: "muted", wrap: false },
                                {
                                    type: "button",
                                    text: "刷新",
                                    compact: true,
                                    onClick: function () { refreshAll(); ctx.ui.update(pageHandle); }
                                }
                            ]
                        },
                        { type: "row", spacing: 10, children: searchRow }
                    ]
                },
                { type: "column", key: "instance-list", spacing: 10, children: buildInstanceCards() }
            ]
        };
    }

    function readMods() {
        modList = (modInstance && can("mods.read")) ? ctx.instances.mods(modInstance.id) : [];
    }

    function buildModRows() {
        var rows = [];
        for (var i = 0; i < modList.length; ++i) {
            (function (m) {
                var fileName = String(m.file || m.fileName || "");
                var enabled = m.enabled !== false;
                rows.push({
                    type: "card",
                    padding: 10,
                    children: [{
                        type: "row",
                        spacing: 14,
                        children: [
                            {
                                type: "column",
                                spacing: 2,
                                children: [
                                    { type: "text", text: (m.name && String(m.name).length > 0) ? String(m.name) : fileName, size: 13, wrap: false },
                                    { type: "text", text: fileName + (m.version ? " · v" + m.version : ""), tone: "muted", size: 11, wrap: false }
                                ]
                            },
                            {
                                type: "button",
                                text: enabled ? "禁用" : "启用",
                                compact: true,
                                onClick: function () {
                                    ctx.instances.setModEnabled(modInstance.id, fileName, !enabled);
                                    readMods();
                                    if (modDialogHandle) ctx.ui.update(modDialogHandle);
                                }
                            }
                        ]
                    }]
                });
            })(modList[i]);
        }
        if (rows.length === 0) {
            rows.push({ type: "text", text: "该实例暂无 Mod 或尚未读取到列表", tone: "muted" });
        }
        return rows;
    }

    function openModDialog(it) {
        modInstance = { id: String(it.id || ""), name: String(it.name || it.id || "") };
        readMods();
        modDialogHandle = ctx.ui.openDialog({
            id: "mods",
            title: "Mod 速管 · " + modInstance.name,
            render: function () {
                return {
                    type: "column",
                    spacing: 10,
                    children: [
                        {
                            type: "row",
                            spacing: 10,
                            children: [
                                {
                                    type: "button",
                                    text: "打开 Mod 目录",
                                    variant: "primary",
                                    compact: true,
                                    onClick: function () { ctx.instances.openModsFolder(modInstance.id); }
                                },
                                { type: "text", text: "点击开关右侧按钮可禁用/启用，右上角 × 关闭", tone: "muted", size: 12 }
                            ]
                        },
                        { type: "column", spacing: 8, children: buildModRows() }
                    ]
                };
            }
        });
    }

    ctx.effect(function () {
        refreshAll();
        pageHandle = ctx.ui.registerPage({
            id: "panel",
            title: "快捷启动面板",
            subtitle: "快捷启动实例与 Mod 管理",
            icon: "bolt",
            group: "plugins",
            render: function () { return buildPageTree(); }
        });
        return function () { pageHandle = ""; modDialogHandle = ""; };
    });

    setInterval(function () {
        if (!pageHandle) return;
        var prev = runningSignature;
        refreshRunningMap();
        if (prev !== runningSignature) refreshList();
    }, 1500);
}
