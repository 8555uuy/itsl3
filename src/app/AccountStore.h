#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QVariantList>

class AccountStore {
public:
    AccountStore();
    QVariantList accounts() const;
    QString currentId() const;
    QJsonObject current() const;
    QJsonObject byId(const QString& id) const;
    QJsonObject addOffline(const QString& name, QString* error);
    static QString avatarCachePath(const QString& avatarUrl);
    QJsonObject addExternal(const QString& name, const QString& uuid, const QString& token,
                            const QString& server, const QString& authlibPath);
    // 微软正版账号：按 uuid 合并，存在则更新令牌并选中，不存在则新增
    QJsonObject saveMicrosoft(const QString& name, const QString& uuid, const QString& accessToken,
                              const QString& refreshToken, qint64 expiresAt, const QString& skinUrl);
    // 刷新令牌时仅按账号 id 更新，不改变当前选中账号
    QJsonObject updateMicrosoft(const QString& id, const QString& name, const QString& uuid,
                                const QString& accessToken, const QString& refreshToken,
                                qint64 expiresAt, const QString& skinUrl);
    void setCurrent(const QString& id);
    void remove(const QString& id);

private:
    void load();
    bool save() const;
    QJsonArray m_accounts;
    QString m_currentId;
};
