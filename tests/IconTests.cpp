#include "InstanceIcon.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonObject>
#include <QTemporaryDir>
#include <iostream>

namespace {
int failures = 0;
void expect(bool cond, const char* msg) {
    if (!cond) {
        std::cout << "FAIL: " << msg << "\n";
        ++failures;
    }
}
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    struct Case { const char* id; const char* type; const char* mainClass; const char* key; };
    const Case cases[] = {
        {"1.21.4", "release", "net.minecraft.client.main.Main", "grass"},
        {"23w31a", "snapshot", "net.minecraft.client.main.Main", "command"},
        {"1.20.1-pre1", "snapshot", "net.minecraft.client.main.Main", "command"},
        {"b1.7.3", "old_beta", "net.minecraft.client.Minecraft", "cobble"},
        {"a1.0.5", "old_alpha", "net.minecraft.client.Minecraft", "cobble"},
        {"24w14potato", "snapshot", "net.minecraft.client.main.Main", "goldblock"},
        {"1.20.1-Forge_47.2.0", "release", "cpw.mods.bootstraplauncher.BootstrapLauncher", "anvil"},
        {"1.20.1-forge-47.2.0", "release", "net.minecraft.client.main.Main", "anvil"},
        {"fabric-loader-0.15.7-1.20.1", "release", "net.fabricmc.loader.impl.launch.knot.KnotClient", "fabric"},
        {"neoforge-21.1.0", "release", "cpw.mods.bootstraplauncher.BootstrapLauncher", "neoforge"},
        {"1.20.1-OptiFine_HD_U_I6", "release", "net.minecraft.client.main.Main", "grasspath"},
    };
    for (const auto& c : cases) {
        QJsonObject raw{{"type", QLatin1String(c.type)}};
        QJsonObject resolved{{"mainClass", QLatin1String(c.mainClass)}};
        const QString got = instanceicon::autoKeyFor(QLatin1String(c.id), raw, resolved);
        if (got != QLatin1String(c.key)) {
            std::cout << "case " << c.id << " expected " << c.key << " got " << got.toStdString() << "\n";
        }
        expect(got == QLatin1String(c.key), c.id);
    }
    // Old version stays cobble even with Forge-like strings
    expect(instanceicon::autoKeyFor("b1.7.3-Forge", QJsonObject{{"type", "old_beta"}}, QJsonObject{}) == "cobble",
           "old beta with forge remains cobble");

    QTemporaryDir tmp;
    expect(tmp.isValid(), "temp dir valid");
    const QString dir = tmp.path();

    // custom builtin icon via Setup.ini
    QString err;
    expect(instanceicon::setIcon(dir, "command", QString(), &err), "set builtin icon");
    QFile setup(dir + "/PCL/Setup.ini");
    expect(setup.open(QIODevice::ReadOnly | QIODevice::Text), "Setup.ini written");
    const QString content = QString::fromUtf8(setup.readAll());
    expect(content.contains("LogoCustom=True"), "LogoCustom true written");
    expect(content.contains("CommandBlock.png"), "Logo value is PCL2-compatible");
    auto info = instanceicon::resolve("1.20.1", dir, QString(), QJsonObject{{"type", "release"}}, QJsonObject{});
    expect(info.custom && info.key == "command" && info.source == instanceicon::builtinSource("command"), "resolve uses custom builtin");

    // custom image file -> PCL/Logo.png
    QImage img(32, 32, QImage::Format_ARGB32);
    img.fill(QColor(200, 60, 40));
    const QString customSrc = dir + "/my-custom.jpg";
    img.save(customSrc, "JPG");
    expect(instanceicon::setIcon(dir, "customFile", customSrc, &err), "set custom image icon");
    info = instanceicon::resolve("1.20.1", dir, QString(), QJsonObject{{"type", "release"}}, QJsonObject{});
    expect(info.custom && info.key == "custom" && info.source.startsWith("file://"), "custom image resolved");

    // auto resets to type icon
    expect(instanceicon::setIcon(dir, "auto", QString(), &err), "reset to auto");
    info = instanceicon::resolve("23w31a", dir, QString(), QJsonObject{{"type", "snapshot"}}, QJsonObject{});
    expect(!info.custom && info.key == "command", "auto snapshot uses command block");
    // Note: PCL/Logo.png still exists on disk from custom image; PCL2 with LogoCustom=False ignores it.
    // Our resolver must match PCL2 behavior and NOT pick up stale Logo.png once LogoCustom=False was written.
    expect(!info.source.startsWith("file://"), "stale Logo.png ignored when LogoCustom=False");

    // external dir PCL2 icon discovered
    const QString extDir = tmp.path() + "/extVersion";
    QDir().mkpath(extDir + "/PCL");
    QImage(16, 16, QImage::Format_ARGB32).save(extDir + "/PCL/Logo.png");
    QFile extSetup(extDir + "/PCL/Setup.ini");
    extSetup.open(QIODevice::WriteOnly | QIODevice::Text);
    extSetup.write("Logo=PCL\\Logo.png\nLogoCustom=True\n");
    extSetup.close();
    info = instanceicon::resolve("packA", dir + "/other", extDir, QJsonObject{{"type", "release"}}, QJsonObject{});
    expect(info.custom && info.source.contains("extVersion"), "external PCL2 icon discovered");

    if (failures == 0) std::cout << "All instance icon tests passed.\n";
    return failures == 0 ? 0 : 1;
}
