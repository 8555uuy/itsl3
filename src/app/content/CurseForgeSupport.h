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
// 从用户输入中提取 CurseForge 直链引用（项目链接、cf:slug 前缀或纯数字 ID）；
// 普通英文单词（如 sodium）不视为直链，避免抢占 Modrinth 关键词搜索。
QString extractProjectRef(const QString& raw);
// CurseForge 官方 API 的 classId（mod=6, shader=6552, modpack=4471）
int classIdForKind(const QString& kind);
QString widgetSegment(const QString& kind);

} // namespace curseforge
