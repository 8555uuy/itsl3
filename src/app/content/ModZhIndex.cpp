#include "ModZhIndex.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <algorithm>

namespace modzh {
namespace {

struct Entry {
    int rank = 0;
    QString zhFull;        // 原始中文名（可能带 (English) 或 / 别名）
    QString zhBase;        // 去掉括号英文部分的中文主名（小写）
    QStringList aliases;   // zhBase 按 / 拆分的别名
    QString mrSlug;
    QString cfSlug;
    QStringList englishWords;
};

QString extractParenText(const QString& name) {
    const int l = name.indexOf('(');
    const int r = name.lastIndexOf(')');
    if (l < 0 || r <= l) return {};
    return name.mid(l + 1, r - l - 1);
}

QStringList extractWords(const QString& text) {
    static const QRegularExpression splitter("[^A-Za-z0-9]+");
    static const QStringList stopWords{"the", "of", "mod", "and", "forge", "fabric", "for", "quilt", "neoforge", "mc"};
    QStringList words;
    for (const auto& raw : text.split(splitter, Qt::SkipEmptyParts)) {
        const QString w = raw.toLower();
        if (w.size() <= 1 || stopWords.contains(w)) continue;
        bool allDigits = true;
        for (const QChar c : w) if (!c.isDigit()) { allDigits = false; break; }
        if (allDigits) continue;
        if (!words.contains(w)) words.append(w);
    }
    return words;
}

const QVector<Entry>& entries() {
    static const QVector<Entry> data = [] {
        QVector<Entry> out;
        QFile file(":/assets/mod_zh_index.json");
        if (!file.open(QIODevice::ReadOnly)) return out;
        const auto doc = QJsonDocument::fromJson(file.readAll());
        for (const auto& v : doc.array()) {
            const auto arr = v.toArray();
            if (arr.size() < 4) continue;
            Entry e;
            e.rank = arr.at(0).toInt();
            e.zhFull = arr.at(1).toString();
            e.mrSlug = arr.at(2).toString();
            e.cfSlug = arr.at(3).toString();
            e.zhBase = e.zhFull.section('(', 0, 0).trimmed().toLower();
            for (const auto& alias : e.zhBase.split('/', Qt::SkipEmptyParts)) {
                const QString a = alias.trimmed();
                if (!a.isEmpty()) e.aliases.append(a);
            }
            if (e.zhBase.contains('/')) {
                // 保留完整斜杠组合以便整体命中
            }
            e.englishWords = extractWords(extractParenText(e.zhFull));
            // 若中文名括号里没英文（例如某些纯英文括号名），回退用 slug 分词
            if (e.englishWords.isEmpty()) {
                const QString slug = QString(!e.mrSlug.isEmpty() ? e.mrSlug : e.cfSlug).replace('-', ' ').replace('_', ' ');
                e.englishWords = extractWords(slug);
            }
            out.append(e);
        }
        return out;
    }();
    return data;
}

bool hasCjk(const QString& s) {
    for (const QChar c : s) if (c.unicode() >= 0x4e00 && c.unicode() <= 0x9fff) return true;
    return false;
}

int matchScore(const Entry& e, const QString& q) {
    int best = 0;
    auto scoreName = [&](const QString& n) {
        if (n.isEmpty()) return 0;
        if (n == q) return 100;
        if (n.startsWith(q)) return 60;
        if (n.contains(q)) return 30;
        return 0;
    };
    best = std::max(best, scoreName(e.zhBase));
    for (const auto& a : e.aliases) best = std::max(best, scoreName(a));
    return best;
}

} // namespace

QVector<ZhMatch> searchChinese(const QString& query, int limit) {
    const QString q = query.trimmed().toLower();
    if (q.isEmpty() || !hasCjk(q)) return {};
    struct Scored { int score; const Entry* e; };
    QVector<Scored> hits;
    for (const auto& e : entries()) {
        const int s = matchScore(e, q);
        if (s > 0) hits.append({s, &e});
    }
    std::sort(hits.begin(), hits.end(), [](const Scored& a, const Scored& b) {
        if (a.score != b.score) return a.score > b.score;
        if (a.e->zhBase.size() != b.e->zhBase.size()) return a.e->zhBase.size() < b.e->zhBase.size();
        if (a.e->rank != b.e->rank) return a.e->rank < b.e->rank;
        // 同一行同分词条：优先主 slug（更短，如 create 优先于 create-fabric）
        const QString& sa = !a.e->mrSlug.isEmpty() ? a.e->mrSlug : a.e->cfSlug;
        const QString& sb = !b.e->mrSlug.isEmpty() ? b.e->mrSlug : b.e->cfSlug;
        if (sa.size() != sb.size()) return sa.size() < sb.size();
        return sa < sb;
    });
    QVector<ZhMatch> out;
    for (int i = 0; i < hits.size() && i < limit; ++i) {
        const Entry& e = *hits.at(i).e;
        out.append({e.mrSlug, e.cfSlug, e.zhBase, e.englishWords, e.rank});
    }
    return out;
}

} // namespace modzh
