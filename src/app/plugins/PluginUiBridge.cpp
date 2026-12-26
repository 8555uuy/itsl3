#include "PluginUiBridge.h"

#include "PluginContext.h"

#include <QJSValue>
#include <QRegularExpression>

namespace {

const QSet<QString>& allowedNodeTypes() {
    static const QSet<QString> types{
        QStringLiteral("column"), QStringLiteral("row"), QStringLiteral("card"), QStringLiteral("tabs"),
        QStringLiteral("divider"), QStringLiteral("spacer"),
        QStringLiteral("text"), QStringLiteral("badge"), QStringLiteral("callout"),
        QStringLiteral("button"), QStringLiteral("input"), QStringLiteral("textarea"),
        QStringLiteral("number"), QStringLiteral("select"), QStringLiteral("switch"),
        QStringLiteral("progress"), QStringLiteral("logView"),
    };
    return types;
}

const QStringList& propsForType(const QString& type) {
    static const QHash<QString, QStringList> map{
        {QStringLiteral("column"), QStringList{QStringLiteral("spacing")}},
        {QStringLiteral("row"), QStringList{QStringLiteral("spacing")}},
        {QStringLiteral("card"), QStringList{QStringLiteral("title"), QStringLiteral("spacing"), QStringLiteral("padding")}},
        {QStringLiteral("tabs"), QStringList{QStringLiteral("items")}},
        {QStringLiteral("text"), QStringList{QStringLiteral("text"), QStringLiteral("size"), QStringLiteral("bold"), QStringLiteral("tone"), QStringLiteral("wrap")}},
        {QStringLiteral("badge"), QStringList{QStringLiteral("text"), QStringLiteral("tone")}},
        {QStringLiteral("callout"), QStringList{QStringLiteral("text"), QStringLiteral("icon"), QStringLiteral("tone")}},
        {QStringLiteral("button"), QStringList{QStringLiteral("text"), QStringLiteral("icon"), QStringLiteral("variant"), QStringLiteral("compact"), QStringLiteral("enabled")}},
        {QStringLiteral("input"), QStringList{QStringLiteral("value"), QStringLiteral("placeholder"), QStringLiteral("secret"), QStringLiteral("enabled"), QStringLiteral("live")}},
        {QStringLiteral("textarea"), QStringList{QStringLiteral("value"), QStringLiteral("placeholder"), QStringLiteral("enabled"), QStringLiteral("height"), QStringLiteral("live")}},
        {QStringLiteral("number"), QStringList{QStringLiteral("value"), QStringLiteral("min"), QStringLiteral("max"), QStringLiteral("step"), QStringLiteral("enabled")}},
        {QStringLiteral("select"), QStringList{QStringLiteral("value"), QStringLiteral("options"), QStringLiteral("enabled")}},
        {QStringLiteral("switch"), QStringList{QStringLiteral("checked"), QStringLiteral("label"), QStringLiteral("enabled")}},
        {QStringLiteral("progress"), QStringList{QStringLiteral("value"), QStringLiteral("running")}},
        {QStringLiteral("logView"), QStringList{QStringLiteral("lines"), QStringLiteral("maxLines"), QStringLiteral("height")}},
    };
    static const QStringList fallback;
    const auto it = map.constFind(type);
    return it != map.constEnd() ? it.value() : fallback;
}

QStringList allAllowedProps(const QString& type) {
    QStringList keys = propsForType(type);
    keys << QStringLiteral("visible") << QStringLiteral("fillWidth") << QStringLiteral("height");
    return keys;
}

QStringList callbackFieldsForType(const QString& type) {
    if (type == QLatin1String("button")) return {QStringLiteral("onClick")};
    if (type == QLatin1String("input") || type == QLatin1String("textarea"))
        return {QStringLiteral("onChange"), QStringLiteral("onSubmit")};
    if (type == QLatin1String("number") || type == QLatin1String("select")
        || type == QLatin1String("switch") || type == QLatin1String("tabs"))
        return {QStringLiteral("onChange")};
    return {};
}

QVariant normalizeSelectOptions(const QVariant& raw) {
    QVariantList out;
    for (const QVariant& item : raw.toList()) {
        const int t = item.metaType().id();
        if (t == QMetaType::QString || t == QMetaType::QByteArray) {
            out.append(QVariantMap{{QStringLiteral("label"), item.toString()}, {QStringLiteral("value"), item.toString()}});
        } else if (t == QMetaType::QVariantMap) {
            const QVariantMap m = item.toMap();
            const QVariant val = m.value(QStringLiteral("value"));
            const QString label = m.value(QStringLiteral("label")).toString();
            if (val.isValid())
                out.append(QVariantMap{{QStringLiteral("label"), label.isEmpty() ? val.toString() : label}, {QStringLiteral("value"), val}});
        }
        if (out.size() >= 2000) break;
    }
    return out;
}

QVariantMap normalizeNode(const QJSValue& node, QHash<QString, std::shared_ptr<QJSValue>>& callbacks,
                          int& cbSeq, int depth, int& budget) {
    if (depth > 20 || budget <= 0 || !node.isObject()) return {};
    --budget;

    QString type = node.property(QStringLiteral("type")).toString().trimmed();
    if (!allowedNodeTypes().contains(type)) {
        return QVariantMap{
            {QStringLiteral("type"), QStringLiteral("text")},
            {QStringLiteral("text"), QStringLiteral("[未知或不支持的组件类型：%1]").arg(type.left(32))},
            {QStringLiteral("tone"), QStringLiteral("danger")},
        };
    }

    QVariantMap out;
    out.insert(QStringLiteral("type"), type);
    const QString key = node.property(QStringLiteral("key")).toString().trimmed();
    if (!key.isEmpty() && key.size() <= 96) out.insert(QStringLiteral("key"), key);

    for (const QString& field : allAllowedProps(type)) {
        const QJSValue v = node.property(field);
        if (v.isUndefined() || v.isNull() || v.isCallable()) continue;
        if (field == QLatin1String("options")) {
            out.insert(field, normalizeSelectOptions(v.toVariant()));
        } else if (field == QLatin1String("items") && type == QLatin1String("tabs")) {
            QVariantList tabs;
            for (const QVariant& tv : v.toVariant().toList()) {
                const QVariantMap tm = tv.toMap();
                tabs.append(QVariantMap{{QStringLiteral("title"), tm.value(QStringLiteral("title"), tv.toString()).toString().left(60)}});
            }
            out.insert(field, tabs);
        } else if (field == QLatin1String("lines") && type == QLatin1String("logView")) {
            QStringList lines;
            for (const QVariant& lv : v.toVariant().toList()) lines.append(lv.toString().left(16384));
            if (lines.size() > 5000) lines = lines.mid(lines.size() - 5000);
            out.insert(field, lines);
        } else if (field == QLatin1String("height")) {
            out.insert(field, qBound(0, v.toInt(), 1200));
        } else {
            out.insert(field, v.toVariant());
        }
    }

    // logView 的 maxLines 约束
    if (type == QLatin1String("logView")) {
        const int ml = out.contains(QStringLiteral("maxLines")) ? out.value(QStringLiteral("maxLines")).toInt() : 2000;
        out.insert(QStringLiteral("maxLines"), qBound(50, ml, 10000));
        if (!out.contains(QStringLiteral("height"))) out.insert(QStringLiteral("height"), 320);
    }

    // 回调函数字段：存入句柄表并输出字符串 id 给 QML 触发
    for (const QString& field : callbackFieldsForType(type)) {
        const QJSValue fn = node.property(field);
        if (fn.isCallable()) {
            const QString cbId = QStringLiteral("cb%1").arg(++cbSeq);
            callbacks.insert(cbId, std::make_shared<QJSValue>(fn));
            out.insert(field, cbId);
        }
    }

    // 子节点
    const QJSValue children = node.property(QStringLiteral("children"));
    if (children.isArray()) {
        const int len = qMin(children.property(QStringLiteral("length")).toInt(), 1000);
        QVariantList list;
        for (int i = 0; i < len && budget > 0; ++i) {
            const QVariantMap child = normalizeNode(children.property(i), callbacks, cbSeq, depth + 1, budget);
            if (!child.isEmpty()) list.append(child);
        }
        out.insert(QStringLiteral("children"), list);
    }
    return out;
}

void applyPropsToTreeNode(QVariantMap& node, const QString& key, const QVariantMap& props) {
    if (node.value(QStringLiteral("key")).toString() == key) {
        const QStringList allowed = allAllowedProps(node.value(QStringLiteral("type")).toString());
        for (auto it = props.constBegin(); it != props.constEnd(); ++it)
            if (it.key() == QLatin1String("children") || allowed.contains(it.key())) node.insert(it.key(), it.value());
    }
    QVariantList children = node.value(QStringLiteral("children")).toList();
    for (int i = 0; i < children.size(); ++i) {
        QVariantMap cm = children.at(i).toMap();
        applyPropsToTreeNode(cm, key, props);
        children[i] = cm;
    }
    if (node.contains(QStringLiteral("children"))) node.insert(QStringLiteral("children"), children);
}

} // namespace

// ---------------- PluginUiHub ----------------

PluginUiHub::PluginUiHub(QObject* parent) : QObject(parent) {}

QStringList PluginUiHub::overridableBuiltinPages() {
    // 安全底线："plugins"（插件管理页）永不允许被接管，确保用户始终能打开它禁用或恢复插件
    return {QStringLiteral("home"), QStringLiteral("instances"), QStringLiteral("downloads"),
            QStringLiteral("multiplayer"), QStringLiteral("accounts"), QStringLiteral("diagnose"),
            QStringLiteral("feedback"), QStringLiteral("tasks"), QStringLiteral("market"), QStringLiteral("settings")};
}

QString PluginUiHub::routeIdForHandle(const QString& handle) {
    return handle.startsWith(QLatin1String("pg:")) ? (QStringLiteral("pui:") + handle.mid(3)) : QString();
}

QVariantList PluginUiHub::navPages() const {
    QVariantList out;
    for (const auto& v : m_views) {
        if (v.kind != QLatin1String("page")) continue;
        out.append(QVariantMap{
            {QStringLiteral("id"), v.routeId},
            {QStringLiteral("routeId"), v.routeId},
            {QStringLiteral("viewHandle"), v.handle},
            {QStringLiteral("pluginId"), v.pluginId},
            {QStringLiteral("title"), v.title},
            {QStringLiteral("subtitle"), v.subtitle},
            {QStringLiteral("icon"), v.icon.isEmpty() ? QStringLiteral("plug") : v.icon},
            {QStringLiteral("group"), v.group.isEmpty() ? QStringLiteral("plugins") : v.group},
        });
    }
    return out;
}

QVariantList PluginUiHub::overridePages() const {
    QVariantList out;
    for (auto it = m_pageOverrides.constBegin(); it != m_pageOverrides.constEnd(); ++it) {
        const ViewEntry* v = findView(it.value());
        if (!v) continue;
        out.append(QVariantMap{
            {QStringLiteral("id"), v->targetPage},
            {QStringLiteral("routeId"), v->targetPage},
            {QStringLiteral("viewHandle"), v->handle},
            {QStringLiteral("title"), v->title},
            {QStringLiteral("subtitle"), v->subtitle},
            {QStringLiteral("icon"), v->icon},
        });
    }
    return out;
}

QVariantMap PluginUiHub::pageOverrides() const {
    QVariantMap map;
    for (auto it = m_pageOverrides.constBegin(); it != m_pageOverrides.constEnd(); ++it)
        map.insert(it.key(), it.value());
    return map;
}

QVariantMap PluginUiHub::activeDialog() const {
    const ViewEntry* v = findView(m_activeDialogHandle);
    if (!v) return {{QStringLiteral("open"), false}};
    return QVariantMap{
        {QStringLiteral("open"), true},
        {QStringLiteral("handle"), v->handle},
        {QStringLiteral("title"), v->title},
        {QStringLiteral("width"), 680},
    };
}

QVariantList PluginUiHub::slotItems(const QString& slotName) const {
    QVariantList out;
    for (const auto& v : m_views) {
        if (v.kind != QLatin1String("slot") || v.slotName != slotName) continue;
        out.append(QVariantMap{
            {QStringLiteral("handle"), v.handle},
            {QStringLiteral("label"), v.label},
            {QStringLiteral("icon"), v.icon.isEmpty() ? QStringLiteral("plug") : v.icon},
            {QStringLiteral("pluginId"), v.pluginId},
            {QStringLiteral("title"), v.title},
        });
    }
    return out;
}

QVariantMap PluginUiHub::viewTree(const QString& handle) const {
    const ViewEntry* v = findView(handle);
    return v ? decorateTreeWithLogs(*v) : QVariantMap();
}

QVariantMap PluginUiHub::decorateTreeWithLogs(const ViewEntry& entry) const {
    QVariantMap root = entry.tree;
    if (entry.logBuffers.isEmpty()) return root;

    // 递归把 logView 的最新行缓冲填回 tree（仅在取树快照时执行，不修改原缓存）
    std::function<void(QVariantMap&)> fillLogs = [&](QVariantMap& node) {
        if (node.value(QStringLiteral("type")).toString() == QLatin1String("logView")) {
            const QString k = node.value(QStringLiteral("key")).toString();
            if (entry.logBuffers.contains(k)) node.insert(QStringLiteral("lines"), entry.logBuffers.value(k));
        }
        QVariantList children = node.value(QStringLiteral("children")).toList();
        for (int i = 0; i < children.size(); ++i) {
            QVariantMap cm = children.at(i).toMap();
            fillLogs(cm);
            children[i] = cm;
        }
        if (node.contains(QStringLiteral("children"))) node.insert(QStringLiteral("children"), children);
    };
    fillLogs(root);
    return root;
}

PluginUiHub::ViewEntry* PluginUiHub::findView(const QString& handle) {
    for (auto& v : m_views) if (v.handle == handle) return &v;
    return nullptr;
}

const PluginUiHub::ViewEntry* PluginUiHub::findView(const QString& handle) const {
    for (const auto& v : m_views) if (v.handle == handle) return &v;
    return nullptr;
}

PluginUiHub::ViewEntry* PluginUiHub::findOwned(PluginContext* ctx, const QString& handle) {
    ViewEntry* v = findView(handle);
    return (v && ctx && v->owner.data() == ctx) ? v : nullptr;
}

QString PluginUiHub::registerView(PluginContext* ctx, const QString& kind, const QString& viewKey,
                                  const QVariantMap& options, const QString& slotName,
                                  const QString& targetPage) {
    if (!ctx || !ctx->engine()) return {};
    QString handle;
    if (kind == QLatin1String("page") || kind == QLatin1String("override")) {
        handle = QStringLiteral("%1:%2:%3").arg(kind == QLatin1String("page") ? QStringLiteral("pg") : QStringLiteral("ov"),
                                               ctx->pluginId(), viewKey);
    } else {
        handle = QStringLiteral("%1:%2:%3").arg(kind, ctx->pluginId(), viewKey);
    }

    ViewEntry entry;
    entry.handle = handle;
    entry.pluginId = ctx->pluginId();
    entry.kind = kind;
    entry.viewKey = viewKey;
    entry.slotName = slotName;
    entry.targetPage = targetPage;
    entry.routeId = routeIdForHandle(handle);
    entry.title = options.value(QStringLiteral("title"), options.value(QStringLiteral("label"))).toString().trimmed().left(80);
    entry.subtitle = options.value(QStringLiteral("subtitle")).toString().trimmed().left(120);
    entry.icon = options.value(QStringLiteral("icon")).toString().trimmed().left(40);
    entry.group = options.value(QStringLiteral("group"), QStringLiteral("plugins")).toString().trimmed();
    if (entry.group != QLatin1String("game") && entry.group != QLatin1String("support")) entry.group = QStringLiteral("plugins");
    entry.label = options.value(QStringLiteral("label"), entry.title).toString().trimmed().left(40);
    if (entry.label.isEmpty()) entry.label = entry.title;
    entry.owner = ctx;
    const QJSValue renderVal = options.value(QStringLiteral("render")).value<QJSValue>();
    if (!renderVal.isCallable()) return {};
    entry.renderFn = std::make_shared<QJSValue>(renderVal);

    // 覆盖同 handle 的旧注册（例如重注册或热更新），同时先释放其持有的 QJSValue
    for (int i = m_views.size() - 1; i >= 0; --i) {
        if (m_views.at(i).handle == handle) {
            if (m_activeDialogHandle == handle) closeDialogInternal(true);
            if (m_views.at(i).kind == QLatin1String("override"))
                m_pageOverrides.remove(m_views.at(i).targetPage);
            m_views.removeAt(i);
        }
    }

    m_views.append(entry);
    if (!renderEntryByHandle(handle)) {
        for (int i = 0; i < m_views.size(); ++i)
            if (m_views.at(i).handle == handle) { m_views.removeAt(i); break; }
        return {};
    }

    if (kind == QLatin1String("page")) emit navPagesChanged();
    else if (kind == QLatin1String("override")) {
        m_pageOverrides.insert(targetPage, handle);
        emit pageOverridesChanged();
    } else if (kind == QLatin1String("slot")) {
        ++m_slotRevision;
        emit slotItemsChanged();
    } else if (kind == QLatin1String("dialog")) {
        m_activeDialogHandle = handle;
        emit activeDialogChanged();
    }

    return handle;
}

bool PluginUiHub::renderEntryByHandle(const QString& handle) {
    // 快照所需信息（按值拷贝，不在调用 JS 期间持有 m_views 引用，防止回调内重注册导致悬垂）
    QString pluginId;
    QVariantMap props;
    QPointer<PluginContext> ctx;
    std::shared_ptr<QJSValue> fn;
    bool found = false;
    for (const auto& v : m_views) {
        if (v.handle == handle) {
            pluginId = v.pluginId;
            props = v.renderProps;
            ctx = v.owner;
            fn = v.renderFn;
            found = true;
            break;
        }
    }
    if (!found || !ctx || !ctx->engine() || ctx->isDisposed() || !fn) return false;

    const QJSValue propsVal = ctx->engine()->toScriptValue(props);
    bool ok = false;
    QJSValue rendered = ctx->callJsFunction(*fn, QJSValueList{propsVal},
                                            QStringLiteral("ui.render(props)"), 2000, &ok);
    if (!ok || !rendered.isObject()) {
        ctx->reportScriptError(QStringLiteral("ui.render 执行失败"),
                               QStringLiteral("render(props) 必须返回组件树对象"));
        return false;
    }

    QHash<QString, std::shared_ptr<QJSValue>> newCallbacks;
    int cbSeq = 0;
    int budget = 3000;
    const QVariantMap tree = normalizeNode(rendered, newCallbacks, cbSeq, 0, budget);
    if (tree.isEmpty()) return false;

    ViewEntry* v = findView(handle); // JS 执行后重新定位（可能已被插件移除或重注册）
    if (!v || v->owner.data() != ctx.data() || !v->renderFn) return false;
    v->tree = tree;
    v->callbacks = newCallbacks;
    v->logBuffers.clear();
    (void)pluginId;
    return true;
}

bool PluginUiHub::updateView(PluginContext* ctx, const QString& handle) {
    if (!findOwned(ctx, handle)) return false;
    if (!renderEntryByHandle(handle)) return false;
    emit viewTreeChanged(handle);
    if (m_activeDialogHandle == handle) emit activeDialogChanged();
    return true;
}

bool PluginUiHub::setViewProps(PluginContext* ctx, const QString& handle, const QVariantMap& props) {
    ViewEntry* v = findOwned(ctx, handle);
    if (!v) return false;
    v->renderProps = props;
    return updateView(ctx, handle);
}

bool PluginUiHub::patchNode(PluginContext* ctx, const QString& handle, const QString& key, const QVariantMap& props) {
    ViewEntry* v = findOwned(ctx, handle);
    if (!v || key.isEmpty() || props.isEmpty()) return false;
    QVariantMap cleanProps;
    for (auto it = props.constBegin(); it != props.constEnd(); ++it) {
        if (it.key() != QLatin1String("key") && it.key() != QLatin1String("type"))
            cleanProps.insert(it.key(), it.value());
    }
    // children 局部替换：经 normalizeNode 重新校验属性并注册新回调（仅容器子树刷新，不影响同级输入框焦点）
    if (cleanProps.contains(QStringLiteral("children"))) {
        const QVariantList rawChildren = cleanProps.value(QStringLiteral("children")).toList();
        if (rawChildren.size() > 1000 || !v->owner || !v->owner->engine()) {
            cleanProps.remove(QStringLiteral("children"));
        } else {
            QJSEngine* eng = v->owner->engine();
            QVariantList normalizedList;
            QHash<QString, std::shared_ptr<QJSValue>> newCbs;
            int cbSeq = m_nextPatchCbSeq;
            int budget = 3000;
            for (const QVariant& item : rawChildren) {
                const QJSValue childJs = eng->toScriptValue(item);
                if (!childJs.isObject()) continue;
                const QVariantMap child = normalizeNode(childJs, newCbs, cbSeq, 1, budget);
                if (!child.isEmpty()) normalizedList.append(child);
            }
            m_nextPatchCbSeq = cbSeq + 1;
            for (auto it = newCbs.constBegin(); it != newCbs.constEnd(); ++it)
                v->callbacks.insert(it.key(), it.value());
            cleanProps.insert(QStringLiteral("children"), normalizedList);
        }
    }
    applyPropsToTreeNode(v->tree, key, cleanProps);
    emit nodePatched(handle, key, cleanProps);
    return true;
}

bool PluginUiHub::appendLog(PluginContext* ctx, const QString& handle, const QString& key, const QString& line, int maxLines) {
    ViewEntry* v = findOwned(ctx, handle);
    if (!v || key.isEmpty()) return false;
    const int limit = qBound(50, maxLines, 10000);
    QStringList& buf = v->logBuffers[key];
    buf.append(line.left(16384));
    if (buf.size() > limit) buf = buf.mid(buf.size() - limit);
    emit logAppended(handle, key, line.left(16384), limit);
    return true;
}

bool PluginUiHub::triggerEvent(const QString& handle, const QString& callbackId, const QVariantList& args) {
    ViewEntry* v = findView(handle);
    if (!v || !v->owner || v->owner->isDisposed() || v->owner->isCircuitTripped()) return false;
    auto it = v->callbacks.constFind(callbackId);
    if (it == v->callbacks.constEnd() || !it.value() || !it.value()->isCallable()) return false;
    const std::shared_ptr<QJSValue> fn = it.value(); // 拷贝 shared_ptr 防止回调内重渲染清空 map 导致悬空
    PluginContext* ctx = v->owner.data();
    ctx->invokeCallback(fn, args);
    return true;
}

void PluginUiHub::openSlotDialog(const QString& handle, const QVariantMap& props) {
    ViewEntry* v = findView(handle);
    if (!v || v->kind != QLatin1String("slot") || !v->owner || v->owner->isDisposed()) return;
    QVariantMap merged = v->renderProps;
    for (auto it = props.constBegin(); it != props.constEnd(); ++it) merged.insert(it.key(), it.value());
    v->renderProps = merged;
    if (!renderEntryByHandle(handle)) return;
    m_activeDialogHandle = handle;
    emit viewTreeChanged(handle);
    emit activeDialogChanged();
}

void PluginUiHub::closeDialog() {
    closeDialogInternal(false);
}

void PluginUiHub::closeDialogInternal(bool force) {
    (void)force;
    if (m_activeDialogHandle.isEmpty()) return;
    // 移除临时 dialog view；page/slot 视图仅关闭显示，保留注册
    for (int i = 0; i < m_views.size(); ++i) {
        if (m_views.at(i).handle == m_activeDialogHandle && m_views.at(i).kind == QLatin1String("dialog")) {
            m_views.removeAt(i);
            break;
        }
    }
    m_activeDialogHandle.clear();
    emit activeDialogChanged();
}

int PluginUiHub::restoreAllOverrides() {
    const int count = m_pageOverrides.size();
    if (count == 0) return 0;
    for (int i = m_views.size() - 1; i >= 0; --i) {
        if (m_views.at(i).kind == QLatin1String("override")) m_views.removeAt(i);
    }
    m_pageOverrides.clear();
    emit pageOverridesChanged();
    return count;
}

void PluginUiHub::removeViewsByContext(PluginContext* ctx) {
    if (!ctx) return;
    bool navChanged = false, ovChanged = false, slotChanged = false, dialogChanged = false;
    for (int i = m_views.size() - 1; i >= 0; --i) {
        if (m_views.at(i).owner.data() != ctx) continue;
        const ViewEntry removed = m_views.takeAt(i);
        if (removed.kind == QLatin1String("page")) navChanged = true;
        else if (removed.kind == QLatin1String("override")) {
            m_pageOverrides.remove(removed.targetPage);
            ovChanged = true;
        } else if (removed.kind == QLatin1String("slot")) slotChanged = true;
        if (m_activeDialogHandle == removed.handle) dialogChanged = true;
    }
    m_activeDialogHandle.clear();
    if (dialogChanged) emit activeDialogChanged();
    if (ovChanged) emit pageOverridesChanged();
    if (navChanged) emit navPagesChanged();
    if (slotChanged) { ++m_slotRevision; emit slotItemsChanged(); }
}

// ---------------- PluginUiScope ----------------

PluginUiScope::PluginUiScope(PluginContext* ctx, PluginUiHub* hub, QObject* parent)
    : QObject(parent), m_context(ctx), m_hub(hub) {
    const QPointer<PluginUiHub> hubGuard(hub);
    m_context->addCppDisposer([hubGuard, ctx = QPointer<PluginContext>(m_context)]() {
        if (hubGuard && ctx) hubGuard->removeViewsByContext(ctx.data());
    });
}

void PluginUiScope::notify(const QString& message, bool error) {
    if (!m_context->isDisposed()) emit m_context->noticeRequested(message.left(300), error);
}

void PluginUiScope::navigate(const QString& pageId) {
    if (!m_context->isDisposed()) emit m_context->navigateRequested(pageId);
}

bool requireUiPermission(PluginContext* ctx, PluginUiHub* hub) {
    if (!ctx || ctx->isDisposed() || !hub) return false;
    if (!ctx->hasPermission(QStringLiteral("ui.declare"))) {
        ctx->reportPermissionDenied(QStringLiteral("ui.declare"));
        return false;
    }
    return true;
}

QString PluginUiScope::registerPage(const QVariantMap& options) {
    if (!requireUiPermission(m_context, m_hub.data())) return {};
    const QString viewKey = options.value(QStringLiteral("id")).toString().trimmed();
    if (!QRegularExpression(QStringLiteral("^[A-Za-z0-9_-]{1,48}$")).match(viewKey).hasMatch()) {
        emit m_context->noticeRequested(QStringLiteral("声明式页面 id 需为 1~48 位字母数字、下划线或短横线"), true);
        return {};
    }
    return m_hub->registerView(m_context, QStringLiteral("page"), viewKey, options);
}

QString PluginUiScope::overridePage(const QString& builtinPageId, const QVariantMap& options) {
    if (!requireUiPermission(m_context, m_hub.data())) return {};
    if (!m_context->hasPermission(QStringLiteral("pages.override"))) {
        m_context->reportPermissionDenied(QStringLiteral("pages.override"));
        return {};
    }
    if (!PluginUiHub::overridableBuiltinPages().contains(builtinPageId)) {
        emit m_context->noticeRequested(QStringLiteral("该页面不允许被插件接管（内置页面：") + builtinPageId + QStringLiteral("）"), true);
        return {};
    }
    return m_hub->registerView(m_context, QStringLiteral("override"), builtinPageId, options, {}, builtinPageId);
}

QString PluginUiScope::registerSlot(const QString& slotName, const QVariantMap& options) {
    if (!requireUiPermission(m_context, m_hub.data())) return {};
    static const QSet<QString> allowedSlots{QStringLiteral("instance.menu"), QStringLiteral("mods.toolbar")};
    if (!allowedSlots.contains(slotName)) {
        emit m_context->noticeRequested(QStringLiteral("不支持的插槽：") + slotName + QStringLiteral("（当前支持 instance.menu、mods.toolbar）"), true);
        return {};
    }
    QString key = options.value(QStringLiteral("id")).toString().trimmed();
    if (key.isEmpty()) key = slotName.section(QLatin1Char('.'), 0, 0);
    return m_hub->registerView(m_context, QStringLiteral("slot"), key, options, slotName);
}

QString PluginUiScope::openDialog(const QVariantMap& options) {
    if (!requireUiPermission(m_context, m_hub.data())) return {};
    QString key = options.value(QStringLiteral("id")).toString().trimmed();
    if (key.isEmpty()) key = QStringLiteral("main");
    return m_hub->registerView(m_context, QStringLiteral("dialog"), key, options);
}

bool PluginUiScope::closeDialog() {
    if (!m_hub) return false;
    const QVariantMap active = m_hub->activeDialog();
    if (active.value(QStringLiteral("open")).toBool()) {
        PluginUiHub::ViewEntry* v = m_hub->findView(active.value(QStringLiteral("handle")).toString());
        if (v && v->owner.data() == m_context) {
            m_hub->closeDialog();
            return true;
        }
    }
    return false;
}

bool PluginUiScope::update(const QString& handle) {
    return m_hub && m_hub->updateView(m_context, handle);
}

bool PluginUiScope::setProps(const QString& handle, const QVariantMap& props) {
    return m_hub && m_hub->setViewProps(m_context, handle, props);
}

bool PluginUiScope::patchNode(const QString& handle, const QString& key, const QVariantMap& props) {
    return m_hub && m_hub->patchNode(m_context, handle, key, props);
}

bool PluginUiScope::appendLog(const QString& handle, const QString& key, const QString& line, int maxLines) {
    return m_hub && m_hub->appendLog(m_context, handle, key, line, maxLines);
}

QString PluginUiScope::routeIdFor(const QString& handle) const {
    return PluginUiHub::routeIdForHandle(handle);
}
