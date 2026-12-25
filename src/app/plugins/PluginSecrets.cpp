#include "PluginSecrets.h"

#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSysInfo>

#ifdef Q_OS_WIN
#include <windows.h>
#include <wincrypt.h>
#endif

namespace itsl3 {
namespace {

QString fallbackMask() {
    // 非 Windows 开发回退：派生本机相关掩码避免直接 base64 明文，真正的安全边界以 Windows DPAPI 为准
    const QByteArray seed = QSysInfo::machineHostName().toUtf8() + QByteArrayLiteral("|itsl3-secrets-v1");
    return QString::fromLatin1(QCryptographicHash::hash(seed, QCryptographicHash::Sha256).toHex());
}

QByteArray xorBytes(const QByteArray& data) {
    const QByteArray mask = fallbackMask().toUtf8();
    QByteArray out = data;
    for (int i = 0; i < out.size(); ++i)
        out[i] = static_cast<char>(out[i] ^ mask.at(i % mask.size()));
    return out;
}

} // namespace

QString SecretCipher::protect(const QString& plain) {
    const QByteArray bytes = plain.toUtf8();
#ifdef Q_OS_WIN
    DATA_BLOB input{static_cast<DWORD>(bytes.size()), reinterpret_cast<BYTE*>(const_cast<char*>(bytes.constData()))};
    DATA_BLOB output{};
    if (CryptProtectData(&input, L"itsl3 plugin secret", nullptr, nullptr, nullptr, 0, &output)) {
        const QByteArray encrypted(reinterpret_cast<const char*>(output.pbData), static_cast<int>(output.cbData));
        LocalFree(output.pbData);
        return QStringLiteral("dpapi:") + QString::fromLatin1(encrypted.toBase64());
    }
#endif
    return QStringLiteral("mask:") + QString::fromLatin1(xorBytes(bytes).toBase64());
}

QString SecretCipher::unprotect(const QString& stored) {
    if (stored.startsWith(QStringLiteral("mask:")))
        return QString::fromUtf8(xorBytes(QByteArray::fromBase64(stored.mid(5).toUtf8())));
    if (!stored.startsWith(QStringLiteral("dpapi:"))) return {};
#ifdef Q_OS_WIN
    const QByteArray encrypted = QByteArray::fromBase64(stored.mid(6).toUtf8());
    DATA_BLOB input{static_cast<DWORD>(encrypted.size()), reinterpret_cast<BYTE*>(const_cast<char*>(encrypted.constData()))};
    DATA_BLOB output{};
    if (CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr, 0, &output)) {
        const QString plain = QString::fromUtf8(reinterpret_cast<const char*>(output.pbData), static_cast<int>(output.cbData));
        LocalFree(output.pbData);
        return plain;
    }
#endif
    return {};
}

PluginSecretsStore::PluginSecretsStore(const QString& filePath) : m_filePath(filePath) {}

bool PluginSecretsStore::load(QMap<QString, QString>* out) const {
    out->clear();
    QFile file(m_filePath);
    if (!file.exists()) return true;
    if (!file.open(QIODevice::ReadOnly)) return false;
    const QJsonObject obj = QJsonDocument::fromJson(file.readAll()).object();
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        if (it.value().isString()) out->insert(it.key(), SecretCipher::unprotect(it.value().toString()));
    }
    return true;
}

bool PluginSecretsStore::save(const QMap<QString, QString>& entries, QString* error) const {
    QJsonObject obj;
    for (auto it = entries.constBegin(); it != entries.constEnd(); ++it)
        obj.insert(it.key(), SecretCipher::protect(it.value()));

    QSaveFile file(m_filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = QStringLiteral("无法打开密钥库文件：") + file.errorString();
        return false;
    }
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    file.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
    if (!file.commit()) {
        if (error) *error = QStringLiteral("写入密钥库失败：") + file.errorString();
        return false;
    }
    return true;
}

bool PluginSecretsStore::get(const QString& key, QString* value) const {
    QMap<QString, QString> entries;
    if (!load(&entries) || !entries.contains(key)) return false;
    if (value) *value = entries.value(key);
    return true;
}

bool PluginSecretsStore::set(const QString& key, const QString& value, QString* error) {
    if (key.isEmpty() || key.size() > 128) {
        if (error) *error = QStringLiteral("密钥名称不合法");
        return false;
    }
    QMap<QString, QString> entries;
    if (!load(&entries)) {
        if (error) *error = QStringLiteral("读取密钥库失败");
        return false;
    }
    entries.insert(key, value.left(16384));
    return save(entries, error);
}

bool PluginSecretsStore::remove(const QString& key, QString* error) {
    QMap<QString, QString> entries;
    if (!load(&entries)) {
        if (error) *error = QStringLiteral("读取密钥库失败");
        return false;
    }
    entries.remove(key);
    return save(entries, error);
}

QStringList PluginSecretsStore::keys() const {
    QMap<QString, QString> entries;
    load(&entries);
    return entries.keys();
}

} // namespace itsl3
