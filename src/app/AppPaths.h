#pragma once
#include <QString>

class AppPaths {
public:
    static QString dataRoot();
    static QString defaultDataRoot();
    static QString customDataRoot();
    static bool setCustomDataRoot(const QString& path, QString* error = nullptr);
    static bool isWritable(const QString& dir);
    static QString instanceDir(const QString& id);
    static QString instanceConfigPath(const QString& id);
    static QString versionsDir();
    static QString librariesDir();
    static QString assetsDir();
    static QString instancesDir();
    static QString runtimesDir();
    static QString logsDir();
    static QString updatesDir();
    static QString avatarCacheDir();
    static QString accountsFile();
    static QString settingsFile();
    static void ensureDirectories();
};
