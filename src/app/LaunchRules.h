#pragma once
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

/// 版本 JSON 的平台规则判定：os 名称 / 架构 / 版本正则与 features。
/// 安装（筛选库与 natives 分类器）和启动（筛选 arguments / 库）共用，语义对齐官方启动器。
namespace LaunchRules {

QString osName();     ///< windows / osx / linux
QString osArch();     ///< x86 / x86_64 / arm64
QString osVersion();  ///< 供 os.version 正则匹配

/// 规则里的 os / features 是否全部匹配。features 未提供的键视为 false。
bool ruleMatches(const QJsonObject& rule, const QHash<QString, bool>& features = {});

/// 按顺序求值：无 rules 时放行；有 rules 时默认拒绝，匹配上哪条就以哪条的 action 为准。
bool allow(const QJsonArray& rules, const QHash<QString, bool>& features = {});

bool libraryAllowed(const QJsonObject& library, const QHash<QString, bool>& features = {});

/// 从 downloads.classifiers 中挑选当前平台（含位数）对应的 natives 压缩包下载对象；没有则返回空对象。
QJsonObject nativeDownload(const QJsonObject& library);

} // namespace LaunchRules
