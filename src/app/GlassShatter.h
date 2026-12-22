#pragma once

#include <QHash>
#include <QImage>
#include <QObject>
#include <QQuickImageProvider>

// 为关闭碎裂动画提供碎片贴图：prepare() 抓取窗口快照，按放射状裂纹切成三角碎片，
// 每块碎片用 QPainter 预渲染成带玻璃切边高光与反光条的小图，再交给 QML 做飞散动画。
class GlassShatterImages : public QQuickImageProvider {
public:
    GlassShatterImages();

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;
    void store(const QString& id, const QImage& image);
    void clearShards();

private:
    QHash<QString, QImage> m_images;
};

class GlassShatter : public QObject {
    Q_OBJECT
public:
    explicit GlassShatter(GlassShatterImages* images, QObject* parent = nullptr);

    // 返回碎片列表：url / bx,by,bw,bh / vx,vy / spin / delay
    Q_INVOKABLE QVariantList prepare(QObject* windowObject, qreal originX, qreal originY);

private:
    GlassShatterImages* m_images;
    int m_generation = 0;
};
