#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>

namespace curseforge {

QString loaderTag(const QString& loader);
// 把官方 API 或 cfwidget 的文件对象归一化为统一结构
QJsonObject normalizeFile(const QJsonObject& file);
// 从归一化文件列表中挑选适配目标实例的文件（优先正式版 + 最新发布时间）
QJsonObject pickFile(const QJsonArray& files, const QString& game, const QString& loader, bool requireLoader);
double downloadsTotal(const QJsonValue& value);
QString htmlToPlainText(const QString& html);
// 从用户输入中提取 CurseForge 项目引用（链接中的 slug 或裸 slug / 数字 ID）
QString extractProjectRef(const QString& raw);
QString widgetSegment(const QString& kind);

} // namespace curseforge
