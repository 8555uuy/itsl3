#include "VersionJson.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>

namespace {

QString libraryKey(const QJsonObject& library) {
    const QString name = library.value("name").toString();
    // 旧版本用 "natives" 字段描述要解压的分类器，和普通库区分开
    const auto natives = library.value("natives");
    if (natives.isObject()) {
        QStringList parts;
        for (auto it = natives.toObject().begin(); it != natives.toObject().end(); ++it) {
            parts << it.key() + "=" + it.value().toString();
        }
        parts.sort();
        return name + "|" + parts.join(',');
    }
    return name;
}

QJsonArray mergeLibraries(const QJsonArray& parent, const QJsonArray& child) {
    QJsonArray result;
    QSet<QString> seen;
    const auto append = [&](const QJsonArray& source) {
        for (const auto& value : source) {
            const auto library = value.toObject();
            const QString key = libraryKey(library);
            if (!key.isEmpty() && seen.contains(key)) continue;
            seen.insert(key);
            result.append(library);
        }
    };
    // 子版本（加载器）的库排在前面，同名库以子版本为准
    append(child);
    append(parent);
    return result;
}

QJsonArray mergeArgumentArray(const QJsonArray& parent, const QJsonArray& child) {
    QJsonArray result = parent;
    for (const auto& value : child) result.append(value);
    return result;
}

} // namespace

QString VersionJson::mavenPath(const QString& rawName) {
    QString name = rawName;
    if (name.isEmpty()) return {};
    QString extension = "jar";
    const int at = name.indexOf('@');
    if (at >= 0) {
        extension = name.mid(at + 1);
        name = name.left(at);
    }
    const auto parts = name.split(':');
    if (parts.size() < 3) return {};
    QString path = parts[0];
    path.replace('.', '/');
    path += "/" + parts[1] + "/" + parts[2] + "/" + parts[1] + "-" + parts[2];
    if (parts.size() > 3 && !parts[3].isEmpty()) path += "-" + parts[3];
    return path + "." + extension;
}

QJsonObject VersionJson::merge(const QJsonObject& parent, const QJsonObject& child) {
    QJsonObject result = parent;
    for (auto it = child.begin(); it != child.end(); ++it) {
        if (it.key() == "inheritsFrom" || it.key() == "libraries" || it.key() == "arguments") continue;
        result.insert(it.key(), it.value());
    }
    result.remove("inheritsFrom");

    if (child.contains("libraries")) {
        result.insert("libraries", mergeLibraries(parent.value("libraries").toArray(), child.value("libraries").toArray()));
    }
    if (child.contains("arguments")) {
        const auto parentArgs = parent.value("arguments").toObject();
        QJsonObject args = child.value("arguments").toObject();
        for (const auto& key : {"game", "jvm"}) {
            const auto merged = mergeArgumentArray(parentArgs.value(key).toArray(), args.value(key).toArray());
            if (!merged.isEmpty() || args.contains(key) || parentArgs.contains(key)) args.insert(key, merged);
        }
        result.insert("arguments", args);
    }
    return result;
}

QJsonObject VersionJson::resolve(const QString& versionsRoot, const QString& id, QString* error) {
    const auto setError = [error](const QString& message) {
        if (error) *error = message;
    };
    if (id.isEmpty()) {
        setError("版本号为空");
        return {};
    }
    // 最多跟随 8 层继承，避免异常 JSON 造成无限递归
    QStringList chain;
    QString current = id;
    QVector<QJsonObject> stack;
    while (true) {
        if (chain.size() > 8) {
            setError("版本继承层级过深：" + id);
            return {};
        }
        if (chain.contains(current)) {
            setError("版本继承存在循环：" + chain.join(" → ") + " → " + current);
            return {};
        }
        const QString path = versionsRoot + "/" + current + "/" + current + ".json";
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            setError("找不到版本 JSON：" + current);
            return {};
        }
        const auto document = QJsonDocument::fromJson(file.readAll());
        if (!document.isObject()) {
            setError("版本 JSON 格式错误：" + current);
            return {};
        }
        const auto json = document.object();
        stack.push_back(json);
        chain << current;
        const QString parentId = json.value("inheritsFrom").toString();
        if (parentId.isEmpty()) break;
        current = parentId;
    }

    QJsonObject merged = stack.last(); // 最顶层的父版本
    for (int i = stack.size() - 2; i >= 0; --i) merged = merge(merged, stack[i]);
    merged.insert("id", id);
    // 加载器版本通常没有自己的客户端 jar，回退到继承链最底层的原版版本号。
    // 例外：Forge / NeoForge 1.17+ 使用 BootstrapLauncher，原版由 Forge 自己的 srg 模块提供，
    // 再把原版 jar 放进 classpath 会与 FML 的 minecraft 模块冲突（PCL2 同样“1.17+ 的 Forge 不寻找 Inherit”）。
    const bool bootstrapLoader = merged.value("mainClass").toString() == "cpw.mods.bootstraplauncher.BootstrapLauncher";
    if (merged.value("jar").toString().isEmpty() && !bootstrapLoader) merged.insert("jar", chain.last());
    return merged;
}

QString VersionJson::clientJarId(const QJsonObject& resolved, const QString& id) {
    const QString jar = resolved.value("jar").toString();
    return jar.isEmpty() ? id : jar;
}
