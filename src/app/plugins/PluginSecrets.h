#pragma once

#include <QMap>
#include <QString>

namespace itsl3 {

/// 敏感字符串加解密：Windows 使用当前用户 DPAPI（dpapi: 前缀），非 Windows 为开发回退混淆并限 0600 文件权限。
namespace SecretCipher {
QString protect(const QString& plain);
QString unprotect(const QString& stored);
}

/// 单插件密钥库（持久化于插件安装目录下的 secrets.json，卸载插件时随目录一并删除）。
/// 所有值写入前经 SecretCipher 加密，绝不以明文落盘。
class PluginSecretsStore {
public:
    explicit PluginSecretsStore(const QString& filePath);

    QString filePath() const { return m_filePath; }

    bool get(const QString& key, QString* value) const;
    bool set(const QString& key, const QString& value, QString* error = nullptr);
    bool remove(const QString& key, QString* error = nullptr);
    QStringList keys() const;

private:
    bool load(QMap<QString, QString>* out) const;
    bool save(const QMap<QString, QString>& entries, QString* error) const;

    QString m_filePath;
};

} // namespace itsl3
