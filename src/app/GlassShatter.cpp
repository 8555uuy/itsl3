#include "GlassShatter.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <QRadialGradient>
#include <QVariantMap>
#include <QVector>

#include <algorithm>
#include <cmath>
#include <iterator>

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr int kSectors = 12;
constexpr double kRingRadii[] = {0, 34, 80, 144, 234, 365, 552, 810, 1160, 1620};

struct Rng {
    quint32 state = 0x5eed1234u;
    double next() {
        state = state * 1664525u + 1013904223u;
        return double(state) / 4294967296.0;
    }
};

struct Pt {
    double x;
    double y;
};

struct Tri {
    Pt a;
    Pt b;
    Pt c;
};

// 柔和白色径向光斑，关闭瞬间盖在撞击点上并很快淡出
QImage makeGlowImage() {
    const int side = 512;
    QImage glow(side, side, QImage::Format_ARGB32_Premultiplied);
    glow.fill(Qt::transparent);
    QPainter p(&glow);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    QRadialGradient g(side / 2.0, side / 2.0, side / 2.0);
    g.setColorAt(0.0, QColor(255, 255, 255, 210));
    g.setColorAt(0.22, QColor(255, 255, 255, 130));
    g.setColorAt(0.48, QColor(255, 255, 255, 52));
    g.setColorAt(0.75, QColor(255, 255, 255, 12));
    g.setColorAt(1.0, QColor(255, 255, 255, 0));
    p.setBrush(g);
    p.drawEllipse(QRectF(0, 0, side, side));
    return glow;
}

// 把快照中三角区域裁出来，并叠上玻璃反光条与切边内发光
QImage renderShard(const QImage& shot, double sx, double sy, int bx, int by, int bw, int bh,
                   const Tri& tri) {
    QPainterPath path;
    path.moveTo(tri.a.x - bx, tri.a.y - by);
    path.lineTo(tri.b.x - bx, tri.b.y - by);
    path.lineTo(tri.c.x - bx, tri.c.y - by);
    path.closeSubpath();

    QImage tile(bw, bh, QImage::Format_ARGB32_Premultiplied);
    tile.fill(Qt::transparent);
    {
        QPainter p(&tile);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.drawImage(QRectF(0, 0, bw, bh), shot, QRectF(bx * sx, by * sy, bw * sx, bh * sy));
    }

    // 抗锯齿三角遮罩：画笔比边线粗一点，相邻碎片边缘轻微重叠，接缝不会发黑
    QImage mask(bw, bh, QImage::Format_ARGB32_Premultiplied);
    mask.fill(Qt::transparent);
    {
        QPainter mp(&mask);
        mp.setRenderHint(QPainter::Antialiasing, true);
        mp.setPen(QPen(Qt::white, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        mp.setBrush(Qt::white);
        mp.drawPath(path);
    }
    {
        QPainter p(&tile);
        p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        p.drawImage(0, 0, mask);
    }

    // 玻璃质感：斜向反光条 + 由宽到窄三层切边高光（最后裁回三角内部）
    QImage fx(bw, bh, QImage::Format_ARGB32_Premultiplied);
    fx.fill(Qt::transparent);
    {
        QPainter p(&fx);
        p.setRenderHint(QPainter::Antialiasing, true);
        QLinearGradient sheen(QPointF(0, 0), QPointF(bw * 0.8, bh * 0.6));
        sheen.setColorAt(0.30, QColor(255, 255, 255, 0));
        sheen.setColorAt(0.46, QColor(255, 255, 255, 42));
        sheen.setColorAt(0.62, QColor(255, 255, 255, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(sheen);
        p.drawRect(QRectF(0, 0, bw, bh));

        p.setBrush(Qt::NoBrush);
        // 先画向内的白色透光晕，再压一条细暗线当裂纹本体（浅色界面上也看得清）
        p.setPen(QPen(QColor(255, 255, 255, 34), 7.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(path);
        p.setPen(QPen(QColor(255, 255, 255, 72), 3.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(path);
        p.setPen(QPen(QColor(255, 255, 255, 130), 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(path);
        p.setPen(QPen(QColor(15, 23, 42, 96), 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(path);

        p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        p.setPen(Qt::NoPen);
        p.drawImage(0, 0, mask);
    }
    {
        QPainter p(&tile);
        p.drawImage(0, 0, fx);
    }
    return tile;
}
} // namespace

GlassShatterImages::GlassShatterImages()
    : QQuickImageProvider(QQuickImageProvider::Image) {
    m_images.insert(QStringLiteral("glow"), makeGlowImage());
}

QImage GlassShatterImages::requestImage(const QString& id, QSize* size, const QSize& requestedSize) {
    Q_UNUSED(requestedSize);
    const auto it = m_images.constFind(id);
    if (it == m_images.constEnd()) return {};
    if (size) *size = it->size();
    return *it;
}

void GlassShatterImages::store(const QString& id, const QImage& image) {
    m_images.insert(id, image);
}

void GlassShatterImages::clearShards() {
    for (auto it = m_images.begin(); it != m_images.end();) {
        if (it.key() == QLatin1String("glow")) ++it;
        else it = m_images.erase(it);
    }
}

GlassShatter::GlassShatter(GlassShatterImages* images, QObject* parent)
    : QObject(parent), m_images(images) {}

QVariantList GlassShatter::prepare(QObject* windowObject, qreal originX, qreal originY) {
    auto* window = qobject_cast<QQuickWindow*>(windowObject);
    if (!window || !m_images) return {};
    const double w = window->width();
    const double h = window->height();
    if (w < 4 || h < 4) return {};

    const QImage shot = window->grabWindow();
    if (shot.isNull()) return {};
    // 高 DPI 下快照是物理像素，这里换算成逻辑坐标的比例
    const double sx = double(shot.width()) / w;
    const double sy = double(shot.height()) / h;

    const double ox = originX;
    const double oy = originY;
    Rng rng;

    // 同心环上的顶点：每圈起始角错开，角度与半径都带抖动，避免规整的蜘蛛网
    QVector<QVector<Pt>> rings;
    for (size_t k = 1; k < std::size(kRingRadii); ++k) {
        QVector<Pt> ring;
        const double phase = rng.next() * 2.0 * kPi;
        for (int j = 0; j < kSectors; ++j) {
            const double ang = phase + (double(j) / kSectors) * 2.0 * kPi
                               + (rng.next() - 0.5) * (2.0 * kPi / kSectors) * 0.6;
            const double rr = kRingRadii[k] * (0.84 + rng.next() * 0.32);
            ring.push_back({ox + std::cos(ang) * rr, oy + std::sin(ang) * rr});
        }
        std::sort(ring.begin(), ring.end(), [&](const Pt& p, const Pt& q) {
            return std::atan2(p.y - oy, p.x - ox) < std::atan2(q.y - oy, q.x - ox);
        });
        rings.push_back(ring);
    }

    QVector<Tri> tris;
    // 紧贴撞击点的核心小三角
    for (int j = 0; j < kSectors; ++j) {
        tris.push_back({{ox, oy}, rings[0][j], rings[0][(j + 1) % kSectors]});
    }
    // 相邻两环之间拆三角，随机对角线
    for (int k = 0; k + 1 < rings.size(); ++k) {
        const auto& A = rings[k];
        const auto& B = rings[k + 1];
        for (int j = 0; j < kSectors; ++j) {
            const int j1 = (j + 1) % kSectors;
            if (rng.next() < 0.5) {
                tris.push_back({A[j], A[j1], B[j1]});
                tris.push_back({A[j], B[j1], B[j]});
            } else {
                tris.push_back({A[j], A[j1], B[j]});
                tris.push_back({A[j1], B[j1], B[j]});
            }
        }
    }

    m_images->clearShards();
    ++m_generation;
    const QString gen = QString::number(m_generation);

    QVariantList out;
    out.reserve(tris.size());
    for (const Tri& t : tris) {
        const double minX = std::min(t.a.x, std::min(t.b.x, t.c.x));
        const double maxX = std::max(t.a.x, std::max(t.b.x, t.c.x));
        const double minY = std::min(t.a.y, std::min(t.b.y, t.c.y));
        const double maxY = std::max(t.a.y, std::max(t.b.y, t.c.y));
        if (maxX < 0 || maxY < 0 || minX > w || minY > h) continue;
        const int x0 = int(std::max(0.0, std::floor(minX)));
        const int y0 = int(std::max(0.0, std::floor(minY)));
        const int x1 = int(std::min(w, std::ceil(maxX)));
        const int y1 = int(std::min(h, std::ceil(maxY)));
        const int bw = x1 - x0;
        const int bh = y1 - y0;
        if (bw < 2 || bh < 2) continue;

        const double cx = (t.a.x + t.b.x + t.c.x) / 3.0;
        const double cy = (t.a.y + t.b.y + t.c.y) / 3.0;
        double dx = cx - ox;
        double dy = cy - oy;
        const double dist = std::max(1.0, std::hypot(dx, dy));
        dx /= dist;
        dy /= dist;
        // 越靠近撞击点飞得越急；远处的大块先被顶开，再被重力拽下去
        const double near = std::max(0.0, 1.0 - dist / 560.0);
        const double speed = (120.0 + rng.next() * 260.0) * (1.0 + near * 0.85);
        const double size = std::max(bw, bh);
        const double spin = (rng.next() - 0.5)
                            * std::min(460.0, 150.0 + 9000.0 / std::max(40.0, size));
        // 先整块亮起裂纹停顿一下，远处碎片再依次脱开
        const double delay = 0.13 + std::min(0.05, dist / 1500.0 * 0.05) + rng.next() * 0.035;
        const double vx = dx * speed + (rng.next() - 0.5) * 120.0;
        const double vy = dy * speed * 0.85 - rng.next() * 120.0;

        const QString key = gen + QLatin1Char('_') + QString::number(out.size());
        m_images->store(key, renderShard(shot, sx, sy, x0, y0, bw, bh, t));

        QVariantMap item;
        item.insert(QStringLiteral("url"), QStringLiteral("image://shatter/") + key);
        item.insert(QStringLiteral("bx"), x0);
        item.insert(QStringLiteral("by"), y0);
        item.insert(QStringLiteral("bw"), bw);
        item.insert(QStringLiteral("bh"), bh);
        item.insert(QStringLiteral("vx"), vx);
        item.insert(QStringLiteral("vy"), vy);
        item.insert(QStringLiteral("spin"), spin);
        item.insert(QStringLiteral("delay"), delay);
        out.append(item);
    }
    return out;
}
