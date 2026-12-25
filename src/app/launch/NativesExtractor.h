#pragma once
#include <QJsonObject>
#include <QString>

// 每次启动前把 LWJGL natives 同步到本实例独立目录：
// 忽略 META-INF、按文件大小增量复制、清理多余旧文件、跳过被运行中进程锁定的 DLL。
class NativesExtractor {
public:
    static bool extract(const QJsonObject& resolvedJson, const QString& librariesDir,
                        const QString& targetDir, QString* error = nullptr);
};
