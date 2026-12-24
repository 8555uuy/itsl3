#include "content/ContentProviderRegistry.h"
#include "content/CurseForgeContentProvider.h"
#include "content/CurseForgeSupport.h"
#include "content/ModrinthContentProvider.h"
#include <QDebug>
#include <QJsonArray>
#include <QJsonObject>

namespace {
int failures = 0;

void check(bool ok, const char* message) {
    if (!ok) {
        ++failures;
        qWarning().noquote() << "FAIL:" << message;
    }
}

QJsonDocument jsonDoc(const QByteArray& text) {
    return QJsonDocument::fromJson(text);
}

QByteArray cfProjectJson() {
    QJsonObject file1{
        {"id", 501.0}, {"fileName", "mod-a.jar"}, {"displayName", "Mod A 1.0"},
        {"releaseType", 1}, {"fileDate", "2026-01-02T00:00:00Z"},
        {"gameVersions", QJsonArray{"1.20.1", "Forge"}}, {"fileLength", 1024.0}, {"downloads", 100.0},
        {"downloadUrl", "https://mediafilez.forgecdn.net/files/1/2/mod-a.jar"},
        {"hashes", QJsonArray{QJsonObject{{"algorithm", 1}, {"value", "abc123"}}}}
    };
    QJsonObject file2{
        {"id", 502.0}, {"fileName", ""}, // 无文件名应被过滤
        {"gameVersions", QJsonArray{"1.20.1"}}
    };
    QJsonObject root{
        {"id", 999001.0},
        {"title", "Curse Test Mod"},
        {"summary", "summary text"},
        {"description", "<p>Hello <b>Curse</b></p>"},
        {"thumbnail", "https://media.forgecdn.net/icon.png"},
        {"downloads", QJsonObject{{"total", 123456.0}}},
        {"urls", QJsonObject{{"cf", "https://www.curseforge.com/minecraft/mc-mods/curse-test"}}},
        {"members", QJsonArray{QJsonObject{{"title", "AuthorCF"}}}},
        {"categories", QJsonArray{QJsonObject{{"name", "Utility"}}}},
        {"created_at", "2025-12-01T00:00:00Z"},
        {"files", QJsonArray{file1, file2}}
    };
    return QJsonDocument(root).toJson();
}
} // namespace

int main() {
    // 1. 注册表路由与默认回退
    ContentHostServices services;
    QString lastMirroredUrl;
    int mirroredCalls = 0;
    services.getMirroredJson = [&lastMirroredUrl, &mirroredCalls](const QString& url, ContentJsonCallback done) {
        lastMirroredUrl = url;
        ++mirroredCalls;
        done({}, "未设置 mock 响应");
    };
    ContentProviderRegistry registry;
    registry.registerProvider(std::make_unique<ModrinthContentProvider>(services));
    registry.registerProvider(std::make_unique<CurseForgeContentProvider>(services));
    check(registry.defaultProvider() && registry.defaultProvider()->id() == "modrinth", "默认源应为 modrinth");
    check(registry.find("unknown-source")->id() == "modrinth", "未知 source 应回退默认源");
    check(registry.providerForQuery("mod", "https://www.curseforge.com/minecraft/mc-mods/sodium")->id() == "curseforge",
          "CF 链接应路由到 curseforge");
    check(registry.providerForQuery("mod", "306612")->id() == "curseforge", "数字 ID 应路由到 curseforge");
    check(registry.providerForQuery("mod", "sodium fabric")->id() == "modrinth", "带空格关键词走 modrinth");

    // 2. Modrinth 搜索 / 详情 / 版本映射
    ContentHostServices mrServices;
    QByteArray nextResponse;
    mrServices.getMirroredJson = [&lastMirroredUrl, &mirroredCalls, &nextResponse](const QString& url, ContentJsonCallback done) {
        lastMirroredUrl = url;
        ++mirroredCalls;
        done(nextResponse.isEmpty() ? QJsonDocument() : QJsonDocument::fromJson(nextResponse),
             nextResponse.isEmpty() ? QString("mock error") : QString());
    };
    ModrinthContentProvider mr(mrServices);
    nextResponse = R"({"hits":[{"project_id":"AABB","slug":"sodium","title":"Sodium","description":"desc","downloads":5000000,"icon_url":"https://cdn/icon.png","author":"jelly","categories":["performance"]}]})";
    QVariantList searchResults;
    QString searchError;
    mr.search("mod", "sodium", [&](const QVariantList& r, const QString& e) { searchResults = r; searchError = e; });
    check(searchError.isEmpty() && searchResults.size() == 1, "Modrinth 搜索应返回 1 条结果");
    check(lastMirroredUrl.contains("api.modrinth.com/v2/search") && lastMirroredUrl.contains("limit=24"),
          "Modrinth 搜索 URL 应带分页参数");
    check(searchResults.first().toMap().value("source").toString() == "modrinth"
          && searchResults.first().toMap().value("id").toString() == "AABB", "Modrinth 搜索字段映射");

    const QString longBody(1500, QLatin1Char('x'));
    QJsonObject projectJson{{"id", "AABB"}, {"title", "Sodium"}, {"body", longBody}, {"downloads", 5000000.0},
                            {"license", QJsonObject{{"name", "PolyForm"}}}};
    nextResponse = QJsonDocument(projectJson).toJson();
    QVariantMap detail;
    mr.fetchProject("mod", "AABB", [&](const QVariantMap& d, const QString& e) { detail = d; searchError = e; });
    check(detail.value("title").toString() == "Sodium"
          && detail.value("body").toString().size() == 1201
          && detail.value("license").toString() == "PolyForm"
          && detail.value("source").toString() == "modrinth", "Modrinth 详情字段与 1200 字截断");

    nextResponse = R"([{"id":"v1","version_number":"0.6.0","name":"Sodium 0.6.0","version_type":"release","files":[{"filename":"a.jar","url":"u1","primary":false},{"filename":"sodium.jar","url":"https://cdn/sodium.jar","primary":true,"size":42,"hashes":{"sha1":"deadbeef"}}]}])";
    QVariantList versions;
    mr.fetchVersions("mod", "AABB", [&](const QVariantList& v, const QString& e) { versions = v; searchError = e; });
    check(versions.size() == 1
          && versions.first().toMap().value("filename").toString() == "sodium.jar"
          && versions.first().toMap().value("url").toString() == "https://cdn/sodium.jar"
          && versions.first().toMap().value("sha1").toString() == "deadbeef", "Modrinth 版本应选 primary 文件");

    // 3. CurseForge cfwidget 详情+版本合并请求与字段映射
    int cfCalls = 0;
    ContentJsonCallback pendingWidgetReply;
    ContentHostServices cfServices;
    cfServices.getCfWidget = [&cfCalls, &pendingWidgetReply](const QString& kind, const QString& ref, ContentJsonCallback done) {
        ++cfCalls;
        check(kind == "mod" && ref == "999001", "cfwidget 应透传 kind 与 ref");
        pendingWidgetReply = done; // 模拟异步网络：先存起回调，不立即返回
    };
    CurseForgeContentProvider cf(cfServices);
    check(cf.handlesDirectQuery("mod", "curse-test") && !cf.handlesDirectQuery("mod", "two words"), "CF 直链判定");

    QVariantMap cfDetail;
    QVariantList cfVersions;
    QString cfErr1, cfErr2;
    cf.fetchProject("mod", "999001", [&](const QVariantMap& d, const QString& e) { cfDetail = d; cfErr1 = e; });
    cf.fetchVersions("mod", "999001", [&](const QVariantList& v, const QString& e) { cfVersions = v; cfErr2 = e; });
    check(cfCalls == 1, "CF fetchProject + fetchVersions 并发应只请求一次 cfwidget");
    pendingWidgetReply(QJsonDocument::fromJson(cfProjectJson()), {});
    check(cfErr1.isEmpty() && cfErr2.isEmpty(), "CF 详情与版本请求不应报错");
    check(cfDetail.value("id").toString() == "999001" && cfDetail.value("title").toString() == "Curse Test Mod"
          && cfDetail.value("body").toString() == "Hello Curse"
          && cfDetail.value("source").toString() == "curseforge", "CF 详情字段与 HTML 转纯文本");
    check(cfVersions.size() == 1
          && cfVersions.first().toMap().value("fileId").toString() == "501"
          && cfVersions.first().toMap().value("sha1").toString() == "abc123"
          && cfVersions.first().toMap().value("type").toString() == "release", "CF 版本归一化与过滤空文件名");

    // CF 直链搜索结果
    ContentHostServices cfSearchServices;
    cfSearchServices.getCfWidget = [](const QString&, const QString&, ContentJsonCallback done) {
        done(QJsonDocument::fromJson(cfProjectJson()), {});
    };
    CurseForgeContentProvider cfSearch(cfSearchServices);
    QVariantList cfSearchResults;
    cfSearch.search("mod", "https://www.curseforge.com/minecraft/mc-mods/curse-test",
                    [&](const QVariantList& r, const QString& e) { cfSearchResults = r; check(e.isEmpty(), "CF 搜索 error 为空"); });
    check(cfSearchResults.size() == 1
          && cfSearchResults.first().toMap().value("source").toString() == "curseforge"
          && cfSearchResults.first().toMap().value("downloads").toInt() == 123456, "CF 直链搜索结果字段");

    // 4. CF 错误路径
    ContentHostServices errServices;
    errServices.getCfWidget = [](const QString&, const QString&, ContentJsonCallback done) {
        done(QJsonDocument(), "cfwidget 请求失败：Host Not Found");
    };
    CurseForgeContentProvider cfErr(errServices);
    QString pErr, vErr;
    cfErr.fetchProject("mod", "404", [&](const QVariantMap&, const QString& e) { pErr = e; });
    cfErr.fetchVersions("mod", "404", [&](const QVariantList&, const QString& e) { vErr = e; });
    check(pErr.contains("Host Not Found") && vErr.contains("Host Not Found"), "CF 网络错误应同时透传给详情与版本回调");

    // 5. 共享挑选函数回归
    check(curseforge::widgetSegment("shader") == "shaderpacks" && curseforge::widgetSegment("mod") == "mc-mods",
          "cfwidget segment 映射");
    const auto picked = curseforge::pickFile(
        QJsonArray{
            QJsonObject{{"filename", "b"}, {"type", "release"}, {"date", "2026-01-01T00:00:00.000Z"}, {"gameVersions", QJsonArray{"1.20.1"}}, {"loaders", QJsonArray{"Forge"}}},
            QJsonObject{{"filename", "a"}, {"type", "alpha"}, {"date", "2026-02-01T00:00:00.000Z"}, {"gameVersions", QJsonArray{"1.20.1"}}, {"loaders", QJsonArray{"Forge"}}}
        }, "1.20.1", "forge", true);
    check(picked.value("filename").toString() == "b", "pickFile 应优先 release 而非更新的 alpha");

    if (failures > 0) {
        qWarning() << "ContentProviderTests FAILED:" << failures;
        return 1;
    }
    qInfo() << "ContentProviderTests ALL PASSED";
    return 0;
}
