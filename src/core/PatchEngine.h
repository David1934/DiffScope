// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "DiffEngine.h"

#include <QStringList>
#include <QVector>

namespace qwm {

enum class PatchFormat {
    Unified,   // diff -u 风格
    Normal     // diff 默认风格（a/d/c 命令）
};

struct PatchLine {
    enum class Type { Context, Addition, Deletion };

    Type type = Type::Context;
    QString text;
};

struct PatchHunk {
    int oldStart = 0;
    int oldCount = 0;
    int newStart = 0;
    int newCount = 0;
    QVector<PatchLine> lines;
};

struct PatchFile {
    QString oldName;
    QString newName;
    QVector<PatchHunk> hunks;
};

// 补丁生成与应用。
class PatchEngine
{
public:
    struct Options {
        PatchFormat format = PatchFormat::Unified;
        int contextLines = 3;
        bool includeFileHeaders = true;
    };

    struct ApplyOptions {
        bool ignoreWhitespace = false;
        int fuzz = 0;         // 允许忽略首尾若干行上下文
        int searchWindow = 500; // 偏移搜索范围（行）
    };

    // 默认选项（理由同 MergeEngine：避免嵌套类型在类未完成时实例化）。
    static const Options& defaultOptions();
    static const ApplyOptions& defaultApplyOptions();

    static QString makePatch(const QStringList& oldLines,
                             const QStringList& newLines,
                             const QString& oldName,
                             const QString& newName,
                             const DiffEngine::Options& diffOptions = DiffEngine::Options(),
                             const Options& options = defaultOptions());

    static QString makePatchFromText(const QString& oldText,
                                     const QString& newText,
                                     const QString& oldName,
                                     const QString& newName,
                                     const DiffEngine::Options& diffOptions = DiffEngine::Options(),
                                     const Options& options = defaultOptions());

    static QVector<PatchFile> parse(const QString& patchText, QString* error = nullptr);

    static bool apply(const QStringList& input,
                      const QVector<PatchFile>& patch,
                      QStringList* output,
                      QString* error = nullptr,
                      const ApplyOptions& options = defaultApplyOptions());

    // 读取文件、应用补丁并保存（保留原文件编码与换行风格，默认生成 .orig 备份）。
    static bool applyToFile(const QString& path,
                            const QString& patchText,
                            QString* error = nullptr,
                            bool createBackup = true);
};

} // namespace qwm
