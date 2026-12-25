#pragma once

#include <QString>

/// 1.0.0 插件系统专项测试：DSH 服务注入/事件/分组回收、声明式 UI、ctx.server HTTP+WS、
/// Shell 执行与全盘文件权限、开发者信任模式、插件市场多源聚合与安装签名拦截。
void runPluginV1Tests(const QString& workRoot, int& failures);
