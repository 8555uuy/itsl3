#pragma once
#include <QJsonObject>
#include <QString>
#include <QVariantList>

// 实例图标：规则与资源对齐 PCL2
// - 自定义/整合包图标存放在版本目录 PCL/Setup.ini（Logo、LogoCustom）与 PCL/Logo.png，与 PCL2 互通
// - 自动图标：整合包/自定义 > 远古（圆石）> 愚人节（金块）> 加载器（Fabric/Forge/NeoForge/OptiFine/LiteLoader）
//   > 快照（命令方块）> 正式版（草方块），图标判断顺序对齐 PCL2 的覆盖关系
namespace instanceicon {

// 内置图标 key -> qrc 资源路径
QString builtinSource(const QString& key);
// 内置图标 key -> PCL2 Setup.ini 的 Logo 字符串
QString pclLogoForKey(const QString& key);
// 可选图标列表（key / label / source），供设置下拉框使用
QVariantList iconOptions();
// 内置 key 是否为合法选项
bool isBuiltinKey(const QString& key);

// 自动判定（不含自定义覆盖）使用的内置 key
QString autoKeyFor(const QString& id, const QJsonObject& raw, const QJsonObject& resolved);

// 计算最终图标：localDir 为本地版本目录（versions/<id>），externalDir 为外部版本源目录（可空）
// 返回 {"source": qrc 或 file:// 字符串, "key": 当前 key（自动为 builtin:xxx / pack / custom）, "custom": bool}
struct IconInfo {
    QString source;
    QString key;
    bool custom = false;
};
IconInfo resolve(const QString& id, const QString& localDir, const QString& externalDir,
                 const QJsonObject& raw, const QJsonObject& resolved);

// 设置图标：key 为 "auto"（自动）、内置 key（如 "grass"）或 "customFile"（配合 filePath 复制图片）
bool setIcon(const QString& localDir, const QString& key, const QString& filePath, QString* error = nullptr);

// 将本地已有的图标文件设为实例整合包图标（复制为 PCL/Logo.png）
bool applyPackIconFile(const QString& localDir, const QString& imageFile, QString* error = nullptr);

} // namespace instanceicon
