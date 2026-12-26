#include "PluginRuntime.h"

#include "PluginContext.h"
#include "PluginCoreScopes.h"
#include "PluginBootstrap.h"

#include <QFile>
#include <QTimer>
#include <QVariantMap>

namespace {

QString describeJsError(const QJSValue& err) {
    QString text = err.toString();
    const QJSValue line = err.property(QStringLiteral("lineNumber"));
    if (line.isNumber()) text += QStringLiteral("（第 %1 行）").arg(line.toInt());
    return text.left(500);
}

} // namespace

PluginRuntime::PluginRuntime(const QString& pluginDir, const itsl3::PluginManifest& manifest,
                             const QStringList& grantedPermissions, const QString& storageFilePath,
                             const PluginHostServices& hostServices,
                             LaunchHookRegistry* hooks, PluginEventHub* eventHub, PluginServiceHub* serviceHub,
                             const ConfigBridge& configBridge, QObject* parent,
                             const QString& dataDir, PluginUiHub* uiHub, PluginAiHub* aiHub, PluginCommandHub* commandHub)
    : QObject(parent), m_pluginDir(pluginDir), m_manifest(manifest),
      m_grantedPermissions(grantedPermissions), m_storageFilePath(storageFilePath),
      m_dataDir(dataDir), m_hostServices(hostServices), m_hooks(hooks),
      m_eventHub(eventHub), m_serviceHub(serviceHub), m_uiHub(uiHub), m_aiHub(aiHub), m_commandHub(commandHub), m_configBridge(configBridge) {}

PluginRuntime::~PluginRuntime() {
    stop();
}

bool PluginRuntime::isRunning() const {
    return m_context != nullptr && !m_context->isDisposed();
}

bool PluginRuntime::start(QString* error) {
    stop();
    if (m_manifest.main.isEmpty()) {
        if (error) *error = QStringLiteral("插件未声明 main 脚本");
        return false;
    }
    const QString scriptPath = m_pluginDir + QLatin1Char('/') + m_manifest.main;
    QFile file(scriptPath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("无法读取 main 脚本：") + m_manifest.main;
        return false;
    }
    const QByteArray codeBytes = file.read(4 * 1024 * 1024 + 1);
    if (codeBytes.size() > 4 * 1024 * 1024) {
        if (error) *error = QStringLiteral("main 脚本体积超过 4 MiB 限制");
        return false;
    }

    m_engine = new QJSEngine();
    // 移除 QJSEngine 默认暴露的潜在宿主对象，确保插件只能经注入的白名单 ctx 访问能力
    m_engine->globalObject().deleteProperty(QStringLiteral("Qt"));

    m_hostApi = new PluginHostApi(m_manifest.id, m_manifest.name, m_manifest.version,
                                  m_grantedPermissions, m_storageFilePath, m_hostServices,
                                  nullptr, QStringLiteral("js"));
    m_hostApi->setQmlEngine(m_engine);
    connect(m_hostApi, &PluginHostApi::noticeRequested, this, &PluginRuntime::noticeRequested);
    connect(m_hostApi, &PluginHostApi::navigateRequested, this, &PluginRuntime::navigateRequested);

    const QVariantMap pluginInfo{
        {QStringLiteral("id"), m_manifest.id},
        {QStringLiteral("name"), m_manifest.name},
        {QStringLiteral("version"), m_manifest.version},
        {QStringLiteral("author"), m_manifest.author},
    };
    m_context = new PluginContext(m_manifest.id, pluginInfo, m_grantedPermissions, m_hostApi, m_engine,
                                  m_hooks, m_eventHub, m_serviceHub,
                                  m_configBridge.get, m_configBridge.set, m_configBridge.all,
                                  nullptr, m_uiHub, m_dataDir, m_aiHub, m_commandHub);
    connect(m_context, &PluginContext::noticeRequested, this, &PluginRuntime::noticeRequested);
    connect(m_context, &PluginContext::navigateRequested, this, &PluginRuntime::navigateRequested);
    connect(m_context, &PluginContext::scriptError, this, [this](const QString& detail) {
        emit noticeRequested(QStringLiteral("插件「%1」脚本提示：%2").arg(m_manifest.name, detail), true);
    });
    connect(m_context, &PluginContext::circuitBreakerTripped, this, [this](const QString& reason) {
        emit circuitBreakerTripped(QStringLiteral("插件「%1」已触发安全熔断：%2").arg(m_manifest.name, reason));
    });

    auto failStart = [&](const QString& msg) {
        if (error) *error = msg;
        stop();
        return false;
    };

    // 1) 注入 Facade 与全局工具（setTimeout/setInterval/module/exports/console）
    QJSValue bootRes = m_engine->evaluate(QString::fromUtf8(itsl3::pluginBootstrapJs()), QStringLiteral("__itsl3_bootstrap__.js"));
    if (bootRes.isError())
        return failStart(QStringLiteral("运行时引导初始化失败：") + describeJsError(bootRes));

    const QJSValue ctxObj = m_engine->newQObject(m_context);
    QJSValue setupRes = m_engine->globalObject().property(QStringLiteral("__itsl3SetupGlobals")).call(QJSValueList{ctxObj});
    if (setupRes.isError())
        return failStart(QStringLiteral("全局环境初始化失败：") + describeJsError(setupRes));

    // 2) 执行插件 main.js
    QJSValue evalRes = m_engine->evaluate(QString::fromUtf8(codeBytes), m_manifest.main);
    if (evalRes.isError())
        return failStart(QStringLiteral("main.js 语法或执行错误：") + describeJsError(evalRes));

    // 3) 解析入口（支持 CommonJS module.exports、function apply、plugin.apply 三种导出形态）
    const QJSValue entryObj = m_engine->globalObject().property(QStringLiteral("__itsl3ResolveEntry")).call();
    QJSValue applyFn = entryObj.property(QStringLiteral("fn"));
    if (!applyFn.isCallable())
        return failStart(QStringLiteral("main.js 必须导出 apply(ctx)（function apply 或 module.exports.apply）"));

    const QJSValue depsJs = m_engine->toScriptValue(m_manifest.inject);
    const QJSValue defDepsJs = entryObj.property(QStringLiteral("inject"));
    QJSValue invokeFn = m_engine->globalObject().property(QStringLiteral("__itsl3InvokeApply"));
    QJSValue invokeRet = invokeFn.call(QJSValueList{ctxObj, applyFn, defDepsJs, depsJs});
    if (invokeRet.isError())
        return failStart(QStringLiteral("apply(ctx) 调用异常：") + describeJsError(invokeRet));
    const QVariantMap invokeMap = invokeRet.toVariant().toMap();
    if (!invokeMap.value(QStringLiteral("ok")).toBool())
        return failStart(QStringLiteral("apply(ctx) 启动失败：") + invokeMap.value(QStringLiteral("error")).toString());
    return true;
}

void PluginRuntime::stop() {
    if (m_context) {
        m_context->dispose();   // 在此注销全部钩子、事件、服务、UI 视图并释放其持有的 QJSValue
        delete m_context;
        m_context = nullptr;
    }
    if (m_hostApi) {
        delete m_hostApi;       // 析构清理经旧 host.registerLaunchHook 注册的钩子
        m_hostApi = nullptr;
    }
    if (m_engine) {
        delete m_engine;        // 所有指向本引擎的 QJSValue 均已释放后才销毁引擎
        m_engine = nullptr;
    }
}

void PluginRuntime::notifyConfigChanged(const QString& key, const QVariant& value) {
    if (m_context && !m_context->isDisposed()) {
        if (auto* scope = qobject_cast<PluginConfigScope*>(m_context->config()))
            scope->notifyExternalChange(key, value);
    }
}
