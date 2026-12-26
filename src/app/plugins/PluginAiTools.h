#pragma once

#include "PluginInstanceScopes.h"

#include <QVariantList>
#include <QVariantMap>

/// AI 函数调用内置只读工具集（受控、只读、无需确认即可安全执行）：
/// 实例列表、游戏日志尾部、崩溃报告检索、实例目录内文本文件读取（防路径越界与二进制读取）。
namespace itsl3::AiBuiltinTools {

QVariantList definitions(); // [{name, description, parameters}]
bool isBuiltinTool(const QString& name);
QVariantMap execute(const QString& name, const QVariantMap& args, const PluginHostServices& services);

} // namespace itsl3::AiBuiltinTools
