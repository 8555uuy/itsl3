#include "launch/LaunchHookRegistry.h"
#include <QDebug>

namespace {
int failures = 0;
void check(bool ok, const char* msg) {
    if (!ok) {
        ++failures;
        qWarning().noquote() << "FAIL:" << msg;
    }
}

class LambdaHook : public ILaunchHook {
public:
    LambdaHook(QString id, int priority, std::function<void(const LaunchHookContext&, LaunchHookOptions&)> fn)
        : m_id(std::move(id)), m_priority(priority), m_fn(std::move(fn)) {}
    QString id() const override { return m_id; }
    int priority() const override { return m_priority; }
    void apply(const LaunchHookContext& c, LaunchHookOptions& out) const override { m_fn(c, out); }
private:
    QString m_id;
    int m_priority;
    std::function<void(const LaunchHookContext&, LaunchHookOptions&)> m_fn;
};
} // namespace

int main() {
    {
        LaunchHookRegistry empty;
        QStringList args{"-Xmx2G", "net.minecraft.client.main.Main", "--username", "Steve"};
        QHash<QString, QString> env;
        QString err;
        LaunchHookContext ctx;
        check(empty.applyToArguments(args, "net.minecraft.client.main.Main", ctx, err, env)
              && args.size() == 4 && env.isEmpty(), "空注册表不应修改参数");
    }

    {
        LaunchHookRegistry registry;
        QStringList order;
        registry.addHook(std::make_unique<LambdaHook>("second", 10, [&order](const LaunchHookContext&, LaunchHookOptions& out) {
            order.append("second");
            out.jvmArgs << "-Dsecond=1";
            out.gameArgs << "--second";
            out.environment.insert("ITSL3_HOOK", "second");
        }));
        registry.addHook(std::make_unique<LambdaHook>("first", -5, [&order](const LaunchHookContext& c, LaunchHookOptions& out) {
            order.append("first");
            check(c.versionId == "test-1.20.1", "钩子应收到 versionId 上下文");
            out.jvmArgs << "-Dfirst=1" << "-Dextra=2";
            out.gameArgs << "--first";
            out.environment.insert("ITSL3_HOOK", "first");
            out.environment.insert("EXTRA_ENV", "yes");
        }));
        QStringList args{"-Xmx2G", "Main", "--existing"};
        QHash<QString, QString> env;
        QString err;
        LaunchHookContext ctx;
        ctx.versionId = "test-1.20.1";
        check(registry.applyToArguments(args, "Main", ctx, err, env), "钩子正常执行不应报错");
        check(order == QStringList({"first", "second"}), "钩子应按 priority 升序执行");
        const int mainIdx = args.indexOf("Main");
        check(mainIdx >= 0 && args.indexOf("-Dfirst=1") < mainIdx && args.indexOf("-Dsecond=1") < mainIdx,
              "JVM 参数必须插在 mainClass 之前");
        check(args.last() == "--second" && args.indexOf("--existing") == mainIdx + 1
              && args.indexOf("--first") == mainIdx + 2,
              "游戏参数必须追加在 mainClass 之后且保留原有参数顺序");
        check(env.value("ITSL3_HOOK") == "second" && env.value("EXTRA_ENV") == "yes",
              "后执行的同名环境变量覆盖先前的，其余变量保留");
    }

    {
        LaunchHookRegistry registry;
        registry.addHook(std::make_unique<LambdaHook>("blocker", 0, [](const LaunchHookContext&, LaunchHookOptions& out) {
            out.cancelled = true;
            out.cancelReason = "需要用户确认后才能启动";
        }));
        registry.addHook(std::make_unique<LambdaHook>("after", 20, [](const LaunchHookContext&, LaunchHookOptions& out) {
            out.jvmArgs << "-DshouldNotRun=1";
        }));
        QStringList args{"Main"};
        QHash<QString, QString> env;
        QString err;
        check(!registry.applyToArguments(args, "Main", {}, err, env), "取消启动时 applyToArguments 应返回 false");
        check(err == "需要用户确认后才能启动" && args.size() == 1, "取消原因应透传且不修改参数");
    }

    if (failures > 0) {
        qWarning() << "LaunchHookTests FAILED:" << failures;
        return 1;
    }
    qInfo() << "LaunchHookTests ALL PASSED";
    return 0;
}
