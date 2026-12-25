#pragma once
#include <QString>
#include <QStringList>
#include <QVector>

// 基于 PCL2 WikiEntries 词库的中文 Mod 名 → 英文 slug / 关键词映射（数据源自 MC 百科与 PCL2）
namespace modzh {

struct ZhMatch {
    QString mrSlug;
    QString cfSlug;
    QString chineseName;
    QStringList englishWords; // 括号内英文名清洗后的候选英文词
    int rank = 0;             // 数值越小越热门（原文件按人气降序）
};

// 仅对含中文的查询做匹配；按完全匹配 > 前缀 > 子串，再按人气排序返回前 limit 条
QVector<ZhMatch> searchChinese(const QString& query, int limit = 8);

} // namespace modzh
