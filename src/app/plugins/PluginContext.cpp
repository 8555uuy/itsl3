#include "PluginContext.h"

#include "PluginAiScope.h"
#include "PluginCordisBridge.h"
#include "PluginServerScope.h"
#include "PluginCommands.h"
#include "PluginCrashScope.h"
#include "PluginFileScope.h"
#include "PluginNetScope.h"
#include "PluginProcessScope.h"
#include "PluginSecretsScope.h"
#include "PluginUiBridge.h"

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QThread>
#include <QTimer>

namespace {

QString formatJsError(const QJSValue& err) {
    QString text = err.toString();
    const QJSValue line = err.property(QStringLiteral("lineNumber"));
    if (line.isNumber()) text += QStringLiteral("（第 %1 行）").arg(line.toInt());
    return text.left(500);
}

bool pathWithinRoot(const QString& root, const QString& target) {
#ifdef Q_OS_WIN
    constexpr Qt::CaseSensitivity cs = Qt::CaseInsensitive;
#else
    constexpr Qt::CaseSensitivity cs = Qt::CaseSensitive;
#endif
    const QString r = QDir::cleanPath(root);
    const QString t = QDir::cleanPath(target);
    return t == r || t.startsWith(r + QLatin1Char('/'), cs);
}

/// 对路径的最近已存在祖先做 canonical 解析符号链接，再把尾部相对段拼回，得到真实物理路径。
QString resolveRealPath(const QString& cleanedAbs) {
    QString existing = cleanedAbs;
    QString tail;
    while (!QFileInfo::exists(existing)) {
        const QString parent = QFileInfo(existing).absolutePath();
        if (parent == existing) return {};
        const QString name = QFileInfo(existing).fileName();
        tail = tail.isEmpty() ? name : (name + QLatin1Char('/') + tail);
        existing = parent;
    }
    const QString canon = QFileInfo(existing).canonicalFilePath();
    if (canon.isEmpty()) return {};
    return tail.isEmpty() ? QDir::cleanPath(canon) : QDir::cleanPath(canon + QLatin1Char('/') + tail);
}

QString checkSandboxPath(const QString& rawPath, const QString& baseDir,
                         const QStringList& allowedRoots, QString* error) {
    if (rawPath.trimmed().isEmpty() || rawPath.contains(QChar('\0'))) {
        if (error) *error = QStringLiteral("路径不能为空或包含非法字符");
        return {};
    }
    const QString abs = QDir::cleanPath(QDir(baseDir).absoluteFilePath(rawPath));
    const QString realTarget = resolveRealPath(abs);
    if (realTarget.isEmpty()) {
        if (error) *error = QStringLiteral("无法解析目标路径");
        return {};
    }

    for (const QString& root : allowedRoots) {
        QDir().mkpath(root);
        const QString realRoot = resolveRealPath(QDir::cleanPath(root));
        if (!realRoot.isEmpty() && pathWithinRoot(root, abs) && pathWithinRoot(realRoot, realTarget))
            return abs;
    }
    if (error) *error = QStringLiteral("路径超出允许目录沙箱范围（目标：") + abs.left(120) + QStringLiteral("）");
    return {};
}

} // namespace

PluginContext::PluginContext(const QString& pluginId, const QVariantMap& pluginInfo,
                             const QStringList& grantedPermissions,
                             const PluginHostServices& hostServices, QJSEngine* engine,
                             LaunchHookRegistry* hooks, PluginEventHub* eventHub, PluginServiceHub* serviceHub,
                             const std::function<QVariant(const QString&, const QVariant&)>& configGet,
                             const std::function<bool(const QString&, const QVariant&)>& configSet,
                             const std::function<QVariantMap()>& configAll,
                             QObject* parent, PluginUiHub* uiHub, const QString& dataDir, PluginAiHub* aiHub, PluginCommandHub* commandHub,
                             const QString& storageFilePath)
    : QObject(parent), m_pluginId(pluginId), m_pluginInfo(pluginInfo),
      m_grantedPermissions(grantedPermissions), m_hostServices(hostServices), m_engine(engine),
      m_eventHub(eventHub), m_serviceHub(serviceHub) {
    m_groupStack.push_back(DisposerGroup{});
    m_pluginDataDir = QDir::cleanPath(dataDir.isEmpty()
        ? QDir::temp().absoluteFilePath(QStringLiteral("itsl3-plugin-data") + QLatin1Char('/') + pluginId)
        : dataDir);
    QDir().mkpath(m_pluginDataDir);

    m_launchScope = new PluginLaunchScope(this, hooks, this);
    m_eventScope = new PluginEventScope(this, eventHub, this);
    m_configScope = new PluginConfigScope(this, configGet, configSet, configAll, this);
    m_servicesScope = new PluginServicesScope(this, serviceHub, this);
    m_uiScope = new PluginUiScope(this, uiHub, this);
    m_netScope = new PluginNetScope(this, this);
    m_processScope = new PluginProcessScope(this, this);
    m_fileScope = new PluginFileScope(this, this);
    m_aiScope = new PluginAiScope(this, aiHub, this);
    m_secretsScope = new PluginSecretsScope(this, this);
    m_crashScope = new PluginCrashScope(this, this);
    m_cordisBridge = new PluginCordisBridge(this, this);
    m_serverScope = new PluginServerScope(this, this);
    m_commandScope = new PluginCommandScope(this, commandHub, this);
    m_clipboardScope = new PluginClipboardScope(this);
    m_instanceScope = new PluginInstanceScope(this, this);
    m_storageScope = new PluginStorageScope(storageFilePath.isEmpty()
        ? m_pluginDataDir + QStringLiteral("/storage.json") : storageFilePath, this);
    m_shellScope = new PluginShellScope(this, this);
    m_devScope = new PluginDevScope(this, this);
}


QObject* PluginContext::instances() const { return m_instanceScope; }
QObject* PluginContext::storage() const { return m_storageScope; }
QObject* PluginContext::shell() const { return m_shellScope; }
QObject* PluginContext::launch() const { return m_launchScope; }
QObject* PluginContext::events() const { return m_eventScope; }
QObject* PluginContext::config() const { return m_configScope; }
QObject* PluginContext::services() const { return m_servicesScope; }
QObject* PluginContext::ui() const { return m_uiScope; }
QObject* PluginContext::net() const { return m_netScope; }
QObject* PluginContext::processes() const { return m_processScope; }
QObject* PluginContext::fs() const { return m_fileScope; }
QObject* PluginContext::ai() const { return m_aiScope; }
QObject* PluginContext::secrets() const { return m_secretsScope; }
QObject* PluginContext::crash() const { return m_crashScope; }
QObject* PluginContext::cordis() const { return m_cordisBridge; }
QObject* PluginContext::server() const { return m_serverScope; }
QObject* PluginContext::commands() const { return m_commandScope; }
QObject* PluginContext::clipboard() const { return m_clipboardScope; }
QObject* PluginContext::dev() const { return m_devScope; }

PluginContext::~PluginContext() {
    if (!m_disposed) dispose();
}

QString PluginContext::pluginSecretsFile() const {
    return m_pluginDataDir + QLatin1Char('/') + QStringLiteral("secrets.json");
}

QString PluginContext::instanceRunDirFor(const QString& instanceId) const {
    if (m_hostServices.instanceRunDir)
        return m_hostServices.instanceRunDir(instanceId);
    return {};
}

QString PluginContext::javaPathForGameVersion(const QString& gameVersion) const {
    if (m_hostServices.javaForGameVersion)
        return m_hostServices.javaForGameVersion(gameVersion);
    return {};
}

QString PluginContext::resolveReadablePath(const QString& rawPath, QString* error) const {
    if (hasPermission(QStringLiteral("files.fullAccess"))) {
        if (rawPath.trimmed().isEmpty() || rawPath.contains(QChar('\0'))) {
            if (error) *error = QStringLiteral("路径不能为空或包含非法字符");
            return {};
        }
        const QString abs = QDir::cleanPath(QDir(m_pluginDataDir).absoluteFilePath(rawPath));
        const QString real = resolveRealPath(abs);
        if (!real.isEmpty()) return QDir::cleanPath(abs);
        if (error) *error = QStringLiteral("无法解析目标路径");
        return {};
    }
    QStringList roots;
    roots.append(m_pluginDataDir);
    if (hasPermission(QStringLiteral("instances.read")) || hasPermission(QStringLiteral("mods.read"))) {
        if (m_hostServices.listInstances) {
            const QVariantList instances = m_hostServices.listInstances();
            for (const QVariant& v : instances) {
                const QString dir = instanceRunDirFor(v.toMap().value(QStringLiteral("id")).toString());
                if (!dir.isEmpty()) roots.append(dir);
            }
        }
    }
    return checkSandboxPath(rawPath, m_pluginDataDir, roots, error);
}

QString PluginContext::resolveWritablePath(const QString& rawPath, QString* error) const {
    if (hasPermission(QStringLiteral("files.fullAccess"))) {
        if (rawPath.trimmed().isEmpty() || rawPath.contains(QChar('\0'))) {
            if (error) *error = QStringLiteral("路径不能为空或包含非法字符");
            return {};
        }
        return QDir::cleanPath(QDir(m_pluginDataDir).absoluteFilePath(rawPath));
    }
    QStringList roots;
    roots.append(m_pluginDataDir);
    if (hasPermission(QStringLiteral("files.instanceWrite"))) {
        if (m_hostServices.listInstances) {
            const QVariantList instances = m_hostServices.listInstances();
            for (const QVariant& v : instances) {
                const QString dir = instanceRunDirFor(v.toMap().value(QStringLiteral("id")).toString());
                if (!dir.isEmpty()) roots.append(dir);
            }
        }
    }
    return checkSandboxPath(rawPath, m_pluginDataDir, roots, error);
}

void PluginContext::reportPermissionDenied(const QString& permission) {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_lastPermissionNotice.contains(permission)
        && now - m_lastPermissionNotice.value(permission) < 30000) {
        return; // 30 秒内同一权限拒绝只提示一次，避免定时器循环刷屏
    }
    m_lastPermissionNotice.insert(permission, now);
    emit noticeRequested(QStringLiteral("插件尝试调用未授权能力「%1」，已被拦截").arg(permission), true);
}

void PluginContext::addCrashAnalyzer(const std::shared_ptr<QJSValue>& fn) {
    if (m_disposed || !fn || !fn->isCallable()) return;
    m_crashAnalyzers.append(fn);
    const QPointer<PluginContext> self(this);
    addCppDisposer([self]() { if (self) self->m_crashAnalyzers.clear(); });
}

QVariantList PluginContext::runCrashAnalyzers(const QVariantMap& crashInfo) {
    QVariantList out;
    if (m_disposed || m_circuitTripped || !m_engine) return out;
    const QVector<std::shared_ptr<QJSValue>> list = m_crashAnalyzers;
    for (const auto& fn : list) {
        if (out.size() >= 8) break; // 最多展示 8 条插件诊断卡片，避免刷屏
        if (!fn || !fn->isCallable()) continue;
        bool ok = false;
        const QJSValue ret = callJsFunction(*fn, QJSValueList{m_engine->toScriptValue(crashInfo)},
                                            QStringLiteral("crash.registerAnalyzer"), 1500, &ok);
        if (!ok || !ret.isObject()) continue;
        const QVariantMap m = ret.toVariant().toMap();
        const QString summary = m.value(QStringLiteral("summary")).toString().trimmed().left(500);
        if (summary.isEmpty()) continue;
        QVariantList suggestions;
        for (const QVariant& s : m.value(QStringLiteral("suggestions")).toList()) {
            suggestions.append(s.toString().left(400));
            if (suggestions.size() >= 12) break;
        }
        out.append(QVariantMap{
            {QStringLiteral("title"), m.value(QStringLiteral("title"), m_pluginId).toString().left(80)},
            {QStringLiteral("summary"), summary},
            {QStringLiteral("suggestions"), suggestions},
            {QStringLiteral("severity"), m.value(QStringLiteral("severity"), QStringLiteral("info")).toString()},
        });
    }
    return out;
}

Q_INVOKABLE bool PluginContext::effect(const QJSValue& setup) {
    if (m_disposed || !setup.isCallable() || !m_engine) return false;
    bool ok = false;
    const QJSValue ret = callJsFunction(setup, {}, QStringLiteral("ctx.effect"), kCallbackBudgetMs, &ok);
    if (!ok) return false;
    if (ret.isCallable()) addJsDisposer(ret);
    return true;
}

Q_INVOKABLE bool PluginContext::onDispose(const QJSValue& disposer) {
    if (m_disposed || !disposer.isCallable()) return false;
    addJsDisposer(disposer);
    return true;
}

void PluginContext::addJsDisposer(const QJSValue& fn) {
    if (m_disposed || !fn.isCallable()) return;
    if (m_groupStack.empty()) m_groupStack.push_back(DisposerGroup{});
    m_groupStack.back().js.push_back(fn);
}

void PluginContext::addCppDisposer(std::function<void()> disposer) {
    if (m_disposed) {
        if (disposer) disposer(); // 已释放的上下文上补注册时立即执行，防止泄漏
        return;
    }
    if (!disposer) return;
    if (m_groupStack.empty()) m_groupStack.push_back(DisposerGroup{});
    m_groupStack.back().cpp.push_back(std::move(disposer));
}

quint64 PluginContext::beginDisposerGroup() {
    if (m_disposed) return 0;
    const quint64 id = m_nextGroupId++;
    m_groupStack.push_back(DisposerGroup{id, {}, {}});
    return id;
}

bool PluginContext::commitDisposerGroup(quint64 id) {
    if (m_disposed || id == 0 || m_groupStack.size() <= 1) return false;
    if (m_groupStack.back().id != id) return false;
    DisposerGroup group = std::move(m_groupStack.back());
    m_groupStack.pop_back();
    m_independentGroups.insert(id, std::move(group));
    // 父级分组释放时连带回收该独立分组（例如嵌套 inject 的外层先退出）
    addCppDisposer([self = QPointer<PluginContext>(this), id]() {
        if (self) self->disposeDisposerGroup(id);
    });
    return true;
}

bool PluginContext::rollbackDisposerGroup() {
    if (m_groupStack.size() <= 1) return false;
    DisposerGroup group = std::move(m_groupStack.back());
    m_groupStack.pop_back();
    disposeGroupContents(group);
    return true;
}

void PluginContext::disposeDisposerGroup(quint64 id) {
    auto it = m_independentGroups.find(id);
    if (it == m_independentGroups.end()) return;
    DisposerGroup group = std::move(it.value());
    m_independentGroups.erase(it); // 先移出表再执行清理，避免清理回调递归 disposeGroup 造成死循环
    disposeGroupContents(group);
}

void PluginContext::disposeGroupContents(DisposerGroup& group) {
    while (!group.js.empty()) {
        QJSValue fn = group.js.back();
        group.js.pop_back();
        if (fn.isCallable()) {
            const QJSValue r = fn.call();
            if (r.isError()) qWarning() << "plugin JS group disposer error:" << r.toString();
        }
    }
    std::vector<QJSValue>().swap(group.js);

    while (!group.cpp.empty()) {
        auto fn = std::move(group.cpp.back());
        group.cpp.pop_back();
        if (fn) fn();
    }
    group.cpp.clear();
}

void PluginContext::trackConnection(const QMetaObject::Connection& conn) {
    if (m_disposed) { QObject::disconnect(conn); return; }
    addCppDisposer([conn]() { QObject::disconnect(conn); });
}

Q_INVOKABLE void PluginContext::dispose() {
    if (m_disposed || m_disposing) return;
    m_disposing = true;

    // 先回滚尚未提交的分组栈帧
    while (m_groupStack.size() > 1) {
        DisposerGroup group = std::move(m_groupStack.back());
        m_groupStack.pop_back();
        disposeGroupContents(group);
    }
    // 再回收全部独立分组（如 ctx.inject 活跃实例）
    while (!m_independentGroups.isEmpty()) {
        disposeDisposerGroup(m_independentGroups.begin().key());
    }
    // 最后清理插件主作用域
    if (!m_groupStack.empty()) {
        disposeGroupContents(m_groupStack.front());
        m_groupStack.clear();
    }

    m_disposed = true;
    m_disposing = false;
    emit disposedChanged();
    emit disposed();
}

QJSValue PluginContext::callJsFunction(const QJSValue& fn, const QJSValueList& args,
                                       const QString& where, int budgetMs, bool* ok) {
    if (ok) *ok = false;
    if (m_disposed || m_circuitTripped || !m_engine || !fn.isCallable()) return {};

    // 确保在引擎所属线程执行（若跨线程调用则切回上下文线程）
    if (QThread::currentThread() != thread()) {
        QJSValue result;
        bool localOk = false;
        QMetaObject::invokeMethod(this, [&]() {
            result = callJsFunction(fn, args, where, budgetMs, &localOk);
        }, Qt::BlockingQueuedConnection);
        if (ok) *ok = localOk;
        return result;
    }

    QElapsedTimer timer;
    timer.start();
    QJSValue ret = fn.call(args);
    const int elapsed = static_cast<int>(timer.elapsed());

    if (ret.isError()) {
        ++m_consecutiveErrors;
        reportScriptError(where, formatJsError(ret));
    } else if (budgetMs > 0 && elapsed > budgetMs) {
        ++m_timeoutCount;
        m_consecutiveErrors = 0;
        reportScriptError(where, QStringLiteral("执行耗时 %1ms 超过预算 %2ms，已忽略本次结果").arg(elapsed).arg(budgetMs));
        if (ok) *ok = false;
    } else {
        m_consecutiveErrors = 0;
        if (ok) *ok = true;
        return ret;
    }

    // 触发熔断保护：异步通知 PluginManager 停止运行时，绝不在当前 JS 调用栈内销毁自身
    if (!m_circuitTripped && (m_timeoutCount >= 3 || m_consecutiveErrors >= 5)) {
        m_circuitTripped = true;
        const QString reason = m_timeoutCount >= 3
            ? QStringLiteral("连续超时执行达到 %1 次").arg(m_timeoutCount)
            : QStringLiteral("连续脚本异常达到 %1 次").arg(m_consecutiveErrors);
        QTimer::singleShot(0, this, [this, reason]() {
            if (!m_disposed) emit circuitBreakerTripped(reason);
        });
    }
    return {};
}

void PluginContext::invokeCallback(const std::shared_ptr<QJSValue>& fn, const QVariantList& args) {
    if (!fn || m_disposed || m_circuitTripped || !m_engine) return;
    if (QThread::currentThread() != thread()) {
        const QPointer<PluginContext> self(this);
        QMetaObject::invokeMethod(const_cast<PluginContext*>(this),
                                  [self, fn, args]() { if (self) self->invokeCallback(fn, args); },
                                  Qt::QueuedConnection);
        return;
    }
    QJSValueList jsArgs;
    for (const QVariant& a : args) jsArgs.append(m_engine->toScriptValue(a));
    callJsFunction(*fn, jsArgs, QStringLiteral("回调执行"), kCallbackBudgetMs, nullptr);
}

void PluginContext::reportScriptError(const QString& where, const QString& detail) {
    emit scriptError(where + QStringLiteral("：") + detail.left(300));
}
