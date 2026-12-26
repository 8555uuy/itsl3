// itsl3 标准插件模板：main.js 导出 apply(ctx)，界面由声明式组件树渲染。
function apply(ctx) {
    var count = Number(ctx.storage.get("clicks", 0)) || 0;
    var pageHandle = "";

    function renderBody() {
        var instances = ctx.instances.list();
        var lines = [];
        for (var i = 0; i < instances.length && i < 10; ++i)
            lines.push("• " + (instances[i].name || instances[i].id));
        return {
            type: "column",
            spacing: 14,
            children: [
                {
                    type: "card",
                    title: "你好，itsl3！",
                    children: [
                        { type: "text", text: "这是一个纯 JS 插件，点击按钮后界面局部状态自动刷新。", tone: "muted" },
                        {
                            type: "row",
                            spacing: 10,
                            children: [
                                {
                                    type: "button",
                                    text: "点我计数（已点 " + count + " 次）",
                                    variant: "primary",
                                    onClick: function () {
                                        count += 1;
                                        ctx.storage.set("clicks", count);
                                        if (pageHandle) ctx.ui.update(pageHandle);
                                    }
                                },
                                {
                                    type: "button",
                                    text: "发一条测试通知",
                                    onClick: function () { ctx.ui.notify("来自 hello-itsl3 的通知"); }
                                }
                            ]
                        }
                    ]
                },
                {
                    type: "card",
                    title: "已安装实例（共 " + instances.length + " 个）",
                    children: [{ type: "text", text: lines.length ? lines.join("\n") : "暂无实例", tone: "muted" }]
                }
            ]
        };
    }

    ctx.commands.register("hello.greet", function () {
        ctx.ui.notify("Hello 命令已执行！");
        return "ok";
    }, { title: "示例：打个招呼", description: "演示 ctx.commands 命令注册" });

    pageHandle = ctx.ui.registerPage({
        id: "demo",
        title: "示例面板",
        subtitle: "标准插件模板",
        icon: "sparkle",
        group: "plugins",
        render: renderBody
    });
}
