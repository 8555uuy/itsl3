#include "AccountStore.h"
#include "AppPaths.h"
#include "itsl3/OfflineProfile.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSettings>
#include <QUrl>
#include <QUuid>

#ifdef Q_OS_WIN
#include <windows.h>
#include <wincrypt.h>
#endif

namespace {
QString protectToken(const QString& token) {
#ifdef Q_OS_WIN
    const auto bytes = token.toUtf8();
    DATA_BLOB input{static_cast<DWORD>(bytes.size()), reinterpret_cast<BYTE*>(const_cast<char*>(bytes.constData()))};
    DATA_BLOB output{};
    if (CryptProtectData(&input, L"itsl3 account", nullptr, nullptr, nullptr, 0, &output)) {
        const QString result = QString::fromLatin1(QByteArray(reinterpret_cast<char*>(output.pbData), output.cbData).toBase64());
        LocalFree(output.pbData);
        return "dpapi:" + result;
    }
#endif
    return "plain:" + QString::fromUtf8(token.toUtf8().toBase64());
}

QString unprotectToken(QString stored) {
    if (stored.startsWith("plain:")) return QString::fromUtf8(QByteArray::fromBase64(stored.mid(6).toUtf8()));
    if (!stored.startsWith("dpapi:")) return stored;
#ifdef Q_OS_WIN
    auto bytes = QByteArray::fromBase64(stored.mid(6).toUtf8());
    DATA_BLOB input{static_cast<DWORD>(bytes.size()), reinterpret_cast<BYTE*>(bytes.data())};
    DATA_BLOB output{};
    if (CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr, 0, &output)) {
        const QString result = QString::fromUtf8(reinterpret_cast<char*>(output.pbData), output.cbData);
        LocalFree(output.pbData);
        return result;
    }
#endif
    return {};
}
}

namespace {
// 皮肤站（Blessing Skin 系）角色头像：<站点根>/avatar/player/<角色名>
QString externalAvatarUrl(const QString& type, const QString& server, const QString& name) {
    if (type != "external" || name.isEmpty()) return {};
    const QUrl url(server);
    if (!url.isValid() || url.scheme().isEmpty() || url.host().isEmpty()) return {};
    QString origin = url.scheme() + "://" + url.host();
    if (url.port() > 0) origin += ":" + QString::number(url.port());
    return origin + "/avatar/player/" + QString::fromLatin1(QUrl::toPercentEncoding(name));
}

QJsonObject withAvatarUrl(QJsonObject object) {
    const QString type = object.value("type").toString();
    QString url;
    QString kind = "circle";
    if (type == "microsoft") {
        // 正版皮肤纹理 URL：由前端裁出 8×8 头部区域作为头像
        url = object.value("skinUrl").toString();
        kind = "skin-head";
    } else {
        url = externalAvatarUrl(type, object.value("server").toString(), object.value("name").toString());
    }
    object.insert("avatarUrl", url);
    object.insert("avatarKind", kind);
    QString local;
    if (!url.isEmpty()) {
        const QString path = AccountStore::avatarCachePath(url);
        if (QFile::exists(path)) {
            // 附带修改时间，皮肤头像刷新后 QML 会重新加载
            local = QUrl::fromLocalFile(path).toString()
                + "?v=" + QString::number(QFileInfo(path).lastModified().toMSecsSinceEpoch());
        }
    }
    object.insert("avatarFile", local);
    return object;
}

QJsonObject publicAccount(QJsonObject object) {
    object.remove("token");
    object.remove("refreshToken");
    return object;
}
}

QString AccountStore::avatarCachePath(const QString& avatarUrl) {
    const QString hash = QString::fromLatin1(
        QCryptographicHash::hash(avatarUrl.toUtf8(), QCryptographicHash::Sha1).toHex());
    return AppPaths::avatarCacheDir() + "/" + hash + ".png";
}

AccountStore::AccountStore() { load(); }

void AccountStore::load() {
    QFile file(AppPaths::accountsFile());
    if (file.open(QIODevice::ReadOnly)) {
        m_accounts = QJsonDocument::fromJson(file.readAll()).object().value("accounts").toArray();
    }
    QSettings settings(AppPaths::settingsFile(), QSettings::IniFormat);
    m_currentId = settings.value("accounts/current").toString();
}

bool AccountStore::save() const {
    QSaveFile file(AppPaths::accountsFile());
    if (!file.open(QIODevice::WriteOnly)) return false;
    file.write(QJsonDocument(QJsonObject{{"accounts", m_accounts}}).toJson(QJsonDocument::Compact));
    return file.commit();
}

QVariantList AccountStore::accounts() const {
    QVariantList result;
    for (const auto& value : m_accounts) {
        auto object = value.toObject();
        object["hasToken"] = !value.toObject().value("token").toString().isEmpty();
        result.push_back(withAvatarUrl(publicAccount(object)).toVariantMap());
    }
    return result;
}

QString AccountStore::currentId() const { return m_currentId; }

QJsonObject AccountStore::current() const { return byId(m_currentId); }

QJsonObject AccountStore::byId(const QString& id) const {
    for (const auto& value : m_accounts) {
        auto object = value.toObject();
        if (object.value("id").toString() == id) {
            object["token"] = unprotectToken(object.value("token").toString());
            object["refreshToken"] = unprotectToken(object.value("refreshToken").toString());
            return withAvatarUrl(object);
        }
    }
    return {};
}

QJsonObject AccountStore::addOffline(const QString& name, QString* error) {
    if (!itsl3::OfflineProfile::isValidName(name.toStdString())) {
        if (error) *error = "离线玩家名需为 3–16 位字母、数字或下划线。";
        return {};
    }
    const auto md5 = QCryptographicHash::hash("OfflinePlayer:" + name.toUtf8(), QCryptographicHash::Md5).toHex();
    QJsonObject account{
        {"id", QUuid::createUuid().toString(QUuid::WithoutBraces)},
        {"type", "offline"}, {"name", name},
        {"uuid", QString::fromStdString(itsl3::OfflineProfile::uuidFromMd5Hex(md5.toStdString()))},
        {"token", protectToken("0")}, {"server", ""}, {"authlibPath", ""}
    };
    m_accounts.append(account);
    save();
    m_currentId = account["id"].toString();
    QSettings(AppPaths::settingsFile(), QSettings::IniFormat).setValue("accounts/current", m_currentId);
    return publicAccount(account);
}

QJsonObject AccountStore::addExternal(const QString& name, const QString& uuid, const QString& token,
                                      const QString& server, const QString& authlibPath) {
    QJsonObject account{
        {"id", QUuid::createUuid().toString(QUuid::WithoutBraces)}, {"type", "external"},
        {"name", name}, {"uuid", uuid}, {"token", protectToken(token)},
        {"server", server}, {"authlibPath", authlibPath}
    };
    m_accounts.append(account);
    save();
    m_currentId = account["id"].toString();
    QSettings(AppPaths::settingsFile(), QSettings::IniFormat).setValue("accounts/current", m_currentId);
    return publicAccount(account);
}

QJsonObject AccountStore::saveMicrosoft(const QString& name, const QString& uuid, const QString& accessToken,
                                        const QString& refreshToken, qint64 expiresAt, const QString& skinUrl) {
    for (int i = 0; i < m_accounts.size(); ++i) {
        auto object = m_accounts[i].toObject();
        if (object.value("type").toString() != "microsoft" || object.value("uuid").toString() != uuid) continue;
        object["name"] = name;
        object["token"] = protectToken(accessToken);
        object["refreshToken"] = protectToken(refreshToken);
        object["expiresAt"] = static_cast<double>(expiresAt);
        object["skinUrl"] = skinUrl;
        m_accounts[i] = object;
        save();
        m_currentId = object.value("id").toString();
        QSettings(AppPaths::settingsFile(), QSettings::IniFormat).setValue("accounts/current", m_currentId);
        return publicAccount(object);
    }
    QJsonObject account{
        {"id", QUuid::createUuid().toString(QUuid::WithoutBraces)},
        {"type", "microsoft"}, {"name", name}, {"uuid", uuid},
        {"token", protectToken(accessToken)}, {"refreshToken", protectToken(refreshToken)},
        {"expiresAt", static_cast<double>(expiresAt)}, {"skinUrl", skinUrl},
        {"server", ""}, {"authlibPath", ""}
    };
    m_accounts.append(account);
    save();
    m_currentId = account.value("id").toString();
    QSettings(AppPaths::settingsFile(), QSettings::IniFormat).setValue("accounts/current", m_currentId);
    return publicAccount(account);
}

QJsonObject AccountStore::updateMicrosoft(const QString& id, const QString& name, const QString& uuid,
                                          const QString& accessToken, const QString& refreshToken,
                                          qint64 expiresAt, const QString& skinUrl) {
    for (int i = 0; i < m_accounts.size(); ++i) {
        auto object = m_accounts[i].toObject();
        if (object.value("id").toString() != id || object.value("type").toString() != "microsoft") continue;
        object["name"] = name;
        object["uuid"] = uuid;
        object["token"] = protectToken(accessToken);
        object["refreshToken"] = protectToken(refreshToken);
        object["expiresAt"] = static_cast<double>(expiresAt);
        if (!skinUrl.isEmpty()) object["skinUrl"] = skinUrl;
        m_accounts[i] = object;
        save();
        return publicAccount(object);
    }
    return {};
}

void AccountStore::setCurrent(const QString& id) {
    m_currentId = id;
    QSettings(AppPaths::settingsFile(), QSettings::IniFormat).setValue("accounts/current", id);
}

void AccountStore::remove(const QString& id) {
    for (int i = 0; i < m_accounts.size(); ++i) {
        if (m_accounts[i].toObject().value("id").toString() == id) {
            m_accounts.removeAt(i);
            break;
        }
    }
    save();
    if (m_currentId == id) setCurrent(m_accounts.isEmpty() ? QString() : m_accounts.first().toObject().value("id").toString());
}
