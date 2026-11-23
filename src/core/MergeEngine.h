// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "DiffEngine.h"

#include <QStringList>

namespace qwm {

// 冲突处理方式。Unresolved 表示保留冲突（输出冲突标记）。
enum class MergeChoice {
    Unresolved,
    UseLeft,
    UseRight,
    UseBoth
};

// 一个三路合并冲突区域，记录三方坐标以及在合并结果中的位置。
struct MergeConflict {
    int index = -1;          // 冲突序号（0 起），与 choices 下标对应
    int baseStart = 0;
    int baseCount = 0;
    int leftStart = 0;
    int leftCount = 0;
    int rightStart = 0;
    int rightCount = 0;
    int mergedStart = 0;     // 在合并结果中的起始行
    int mergedCount = 0;     // 冲突区域占用的行数
    MergeChoice choice = MergeChoice::Unresolved;

    bool isResolved() const { return choice != MergeChoice::Unresolved; }
};

// 合并结果的区间（用于三栏视图着色与导航）。
struct MergeHunk {
    enum class Kind {
        Equal,       // 三方一致
        TakeLeft,    // 仅左侧有改动
        TakeRight,   // 仅右侧有改动
        SameChange,  // 两侧改动相同
        Conflict     // 两侧改动不同
    };

    Kind kind = Kind::Equal;
    int baseStart = 0;
    int baseCount = 0;
    int leftStart = 0;
    int leftCount = 0;
    int rightStart = 0;
    int rightCount = 0;
    int mergedStart = 0;
    int mergedCount = 0;
    int conflictIndex = -1;
};

// 三路文本合并引擎（base + left + right -> merged）。
//
// 算法：分别计算 base->left、base->right 的行级对齐，然后按 base 坐标扫描，
// 将两侧的改动区域归并。仅当两侧在同一区域做了不同修改时产生冲突。
class MergeEngine
{
public:
    struct Options {
        DiffEngine::Options diff;
        QString leftLabel = QStringLiteral("LEFT");
        QString rightLabel = QStringLiteral("RIGHT");
        bool useConflictMarkers = false;   // 默认不写标记，便于 UI 内联编辑
        bool markersWithLabels = true;
    };

    struct Result {
        QStringList mergedLines;
        QVector<MergeHunk> hunks;
        QVector<MergeConflict> conflicts;
        int unresolvedCount = 0;

        bool hasConflicts() const { return !conflicts.isEmpty(); }
        bool isClean() const { return conflicts.isEmpty(); }
    };

    // 默认选项。使用函数而不是 `= Options()`，避免 GCC 在 MergeEngine
    // 尚未完成时实例化嵌套类型的默认成员初始化器。
    static const Options& defaultOptions();

    // choices 按冲突序号依次给出；不足的部分按 Unresolved 处理。
    static Result merge3(const QStringList& base,
                         const QStringList& left,
                         const QStringList& right,
                         const QVector<MergeChoice>& choices = QVector<MergeChoice>(),
                         const Options& options = defaultOptions());

    // 便捷重载：直接合并文本（按 \n 切分）。
    static Result merge3Text(const QString& base,
                             const QString& left,
                             const QString& right,
                             const QVector<MergeChoice>& choices = QVector<MergeChoice>(),
                             const Options& options = defaultOptions());

    // 生成一段冲突标记文本（<<<<<<< / ======= / >>>>>>>）。
    static QStringList conflictMarkerLines(const QStringList& leftLines,
                                           const QStringList& rightLines,
                                           const Options& options);

    // 三路比较文件的分类结果（供文件夹三路比较与报表使用）。
    static DiffType classify(const QStringList& base,
                             const QStringList& left,
                             const QStringList& right,
                             const DiffEngine::Options& diffOptions);
};

} // namespace qwm
