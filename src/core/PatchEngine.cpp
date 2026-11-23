// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "PatchEngine.h"
#include "TextDocument.h"

#include <QFile>
#include <QObject>
#include <QRegularExpression>
#include <QSaveFile>

namespace qwm {

const PatchEngine::Options& PatchEngine::defaultOptions()
{
    static const Options options;
    return options;
}

const PatchEngine::ApplyOptions& PatchEngine::defaultApplyOptions()
{
    static const ApplyOptions options;
    return options;
}

namespace {

struct Op {
    PatchLine::Type type = PatchLine::Type::Context;
    QString text;
};

QVector<Op> buildOps(const QVector<DiffBlock>& blocks,
                     const QStringList& oldLines,
                     const QStringList& newLines)
{
    QVector<Op> ops;
    for (const DiffBlock& block : blocks) {
        if (block.equal) {
            for (int k = 0; k < block.leftCount; ++k)
                ops.append({PatchLine::Type::Context, oldLines.at(block.leftStart + k)});
            continue;
        }
        for (int k = 0; k < block.leftCount; ++k)
            ops.append({PatchLine::Type::Deletion, oldLines.at(block.leftStart + k)});
        for (int k = 0; k < block.rightCount; ++k)
            ops.append({PatchLine::Type::Addition, newLines.at(block.rightStart + k)});
    }
    return ops;
}

QString formatRange(int start, int count)
{
    if (count == 1)
        return QString::number(start);
    return QStringLiteral("%1,%2").arg(start).arg(count);
}

QString makeUnified(const QVector<Op>& ops, int context,
                    const QString& oldName, const QString& newName,
                    bool includeHeaders)
{
    QString out;
    if (includeHeaders) {
        out += QStringLiteral("--- ") + oldName + QLatin1Char('\n');
        out += QStringLiteral("+++ ") + newName + QLatin1Char('\n');
    }

    QVector<int> oldPrefix(ops.size() + 1, 0);
    QVector<int> newPrefix(ops.size() + 1, 0);
    QVector<int> changes;
    for (int k = 0; k < ops.size(); ++k) {
        oldPrefix[k + 1] = oldPrefix[k] + (ops[k].type != PatchLine::Type::Addition ? 1 : 0);
        newPrefix[k + 1] = newPrefix[k] + (ops[k].type != PatchLine::Type::Deletion ? 1 : 0);
        if (ops[k].type != PatchLine::Type::Context)
            changes.append(k);
    }

    int ci = 0;
    while (ci < changes.size()) {
        int first = changes[ci];
        int last = first;
        int cj = ci + 1;
        while (cj < changes.size() && changes[cj] - last - 1 < 2 * context) {
            last = changes[cj];
            ++cj;
        }

        const int hs = qMax(0, first - context);
        const int he = qMin(ops.size() - 1, last + context);
        const int oldCount = oldPrefix[he + 1] - oldPrefix[hs];
        const int newCount = newPrefix[he + 1] - newPrefix[hs];
        const int oldStart = (oldCount > 0) ? oldPrefix[hs] + 1 : oldPrefix[hs];
        const int newStart = (newCount > 0) ? newPrefix[hs] + 1 : newPrefix[hs];

        out += QStringLiteral("@@ -%1 +%2 @@")
                   .arg(formatRange(oldStart, oldCount), formatRange(newStart, newCount));
        out += QLatin1Char('\n');

        for (int k = hs; k <= he; ++k) {
            QChar prefix;
            switch (ops[k].type) {
            case PatchLine::Type::Context:  prefix = QLatin1Char(' '); break;
            case PatchLine::Type::Addition: prefix = QLatin1Char('+'); break;
            case PatchLine::Type::Deletion: prefix = QLatin1Char('-'); break;
            }
            out += prefix + ops[k].text + QLatin1Char('\n');
        }

        ci = cj;
    }
    return out;
}

} // namespace

QString PatchEngine::makePatch(const QStringList& oldLines,
                               const QStringList& newLines,
                               const QString& oldName,
                               const QString& newName,
                               const DiffEngine::Options& diffOptions,
                               const Options& options)
{
    const QVector<DiffBlock> blocks = DiffEngine::diffLines(oldLines, newLines, diffOptions);
    const QVector<Op> ops = buildOps(blocks, oldLines, newLines);

    if (options.format == PatchFormat::Normal) {
        QString out;
        int oldNo = 1;
        int newNo = 1;
        for (const DiffBlock& block : blocks) {
            if (block.equal) {
                oldNo += block.leftCount;
                newNo += block.rightCount;
                continue;
            }

            const int oc = block.leftCount;
            const int nc = block.rightCount;
            if (oc == 0) {
                out += QStringLiteral("%1a%2").arg(newNo - 1).arg(formatRange(newNo, nc));
            } else if (nc == 0) {
                out += QStringLiteral("%1d%2").arg(formatRange(oldNo, oc)).arg(newNo - 1);
            } else {
                out += QStringLiteral("%1c%2").arg(formatRange(oldNo, oc), formatRange(newNo, nc));
            }
            out += QLatin1Char('\n');

            for (int k = 0; k < oc; ++k)
                out += QStringLiteral("< ") + oldLines.at(block.leftStart + k) + QLatin1Char('\n');
            if (oc > 0 && nc > 0)
                out += QStringLiteral("---\n");
            for (int k = 0; k < nc; ++k)
                out += QStringLiteral("> ") + newLines.at(block.rightStart + k) + QLatin1Char('\n');

            oldNo += oc;
            newNo += nc;
        }
        return out;
    }

    return makeUnified(ops, options.contextLines, oldName, newName, options.includeFileHeaders);
}

QString PatchEngine::makePatchFromText(const QString& oldText,
                                       const QString& newText,
                                       const QString& oldName,
                                       const QString& newName,
                                       const DiffEngine::Options& diffOptions,
                                       const Options& options)
{
    return makePatch(oldText.split(QLatin1Char('\n')),
                     newText.split(QLatin1Char('\n')),
                     oldName, newName, diffOptions, options);
}

QVector<PatchFile> PatchEngine::parse(const QString& patchText, QString* error)
{
    QVector<PatchFile> files;
    PatchFile current;
    PatchHunk hunk;
    bool haveFile = false;
    bool inHunk = false;

    auto flushHunk = [&]() {
        if (inHunk) {
            current.hunks.append(hunk);
            hunk = PatchHunk();
            inHunk = false;
        }
    };
    auto flushFile = [&]() {
        flushHunk();
        if (haveFile) {
            files.append(current);
            current = PatchFile();
            haveFile = false;
        }
    };

    static const QRegularExpression hunkHeader(
        QStringLiteral(R"(^@@\s+-(\d+)(?:,(\d+))?\s+\+(\d+)(?:,(\d+))?\s+@@)"));

    const QStringList rawLines = patchText.split(QLatin1Char('\n'));
    for (QString line : rawLines) {
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);

        if (line.startsWith(QStringLiteral("--- "))) {
            flushFile();
            current = PatchFile();
            current.oldName = line.mid(4).section(QLatin1Char('\t'), 0, 0).trimmed();
            current.newName = current.oldName;
            haveFile = true;
            continue;
        }
        if (line.startsWith(QStringLiteral("+++ "))) {
            if (haveFile)
                current.newName = line.mid(4).section(QLatin1Char('\t'), 0, 0).trimmed();
            continue;
        }
        if (line.startsWith(QStringLiteral("@@"))) {
            const QRegularExpressionMatch match = hunkHeader.match(line);
            if (!match.hasMatch()) {
                if (error)
                    *error = QObject::tr("Cannot parse patch hunk header: %1").arg(line);
                return files;
            }
            flushHunk();
            hunk = PatchHunk();
            hunk.oldStart = match.captured(1).toInt();
            hunk.oldCount = match.captured(2).isEmpty() ? 1 : match.captured(2).toInt();
            hunk.newStart = match.captured(3).toInt();
            hunk.newCount = match.captured(4).isEmpty() ? 1 : match.captured(4).toInt();
            inHunk = true;
            continue;
        }
        if (!inHunk)
            continue;

        if (line.isEmpty())
            continue;
        const QChar prefix = line.at(0);
        if (prefix == QLatin1Char('\\'))
            continue; // "\ No newline at end of file"
        if (prefix != QLatin1Char(' ') && prefix != QLatin1Char('+') && prefix != QLatin1Char('-')) {
            inHunk = false;
            continue;
        }
        PatchLine pl;
        if (prefix == QLatin1Char(' '))
            pl.type = PatchLine::Type::Context;
        else if (prefix == QLatin1Char('+'))
            pl.type = PatchLine::Type::Addition;
        else
            pl.type = PatchLine::Type::Deletion;
        pl.text = line.mid(1);
        hunk.lines.append(pl);
    }

    flushFile();
    if (files.isEmpty() && error)
        *error = QObject::tr("The patch is empty or its format is not supported");
    return files;
}

bool PatchEngine::apply(const QStringList& input,
                        const QVector<PatchFile>& patch,
                        QStringList* output,
                        QString* error,
                        const ApplyOptions& options)
{
    if (!output) {
        if (error)
            *error = QObject::tr("Output parameter is null");
        return false;
    }

    auto matches = [&options](const QString& a, const QString& b) {
        if (!options.ignoreWhitespace)
            return a == b;
        return a.simplified() == b.simplified();
    };

    QStringList result;
    int pos = 0;

    for (const PatchFile& file : patch) {
        for (const PatchHunk& hunk : file.hunks) {
            int expected = (hunk.oldCount == 0) ? hunk.oldStart : hunk.oldStart - 1;
            expected = qBound(0, expected, input.size());

            auto verifyAt = [&](int start) -> bool {
                int p = start;
                int fuzz = options.fuzz;
                for (const PatchLine& line : hunk.lines) {
                    if (line.type == PatchLine::Type::Addition)
                        continue;
                    if (p >= input.size())
                        return false;
                    const bool ok = matches(input.at(p), line.text);
                    if (!ok) {
                        if (line.type == PatchLine::Type::Context && fuzz > 0) {
                            --fuzz;
                        } else {
                            return false;
                        }
                    }
                    ++p;
                }
                return p - start == hunk.oldCount;
            };

            int found = -1;
            for (int delta = 0; delta <= options.searchWindow && found < 0; ++delta) {
                const int candidates[2] = { expected + delta, expected - delta };
                const int count = (delta == 0) ? 1 : 2;
                for (int c = 0; c < count; ++c) {
                    const int candidate = candidates[c];
                    if (candidate < 0 || candidate > input.size())
                        continue;
                    if (verifyAt(candidate)) {
                        found = candidate;
                        break;
                    }
                }
            }

            if (found < 0) {
                if (error) {
                    *error = QObject::tr("Patch hunk @@ -%1,%2 +%3,%4 @@ cannot be applied to the target file")
                                 .arg(hunk.oldStart).arg(hunk.oldCount)
                                 .arg(hunk.newStart).arg(hunk.newCount);
                }
                return false;
            }

            while (pos < found)
                result.append(input.at(pos++));

            for (const PatchLine& line : hunk.lines) {
                switch (line.type) {
                case PatchLine::Type::Context:
                    result.append(input.at(pos++));
                    break;
                case PatchLine::Type::Deletion:
                    ++pos;
                    break;
                case PatchLine::Type::Addition:
                    result.append(line.text);
                    break;
                }
            }
        }
    }

    while (pos < input.size())
        result.append(input.at(pos++));

    *output = result;
    return true;
}

bool PatchEngine::applyToFile(const QString& path, const QString& patchText,
                              QString* error, bool createBackup)
{
    TextDocument document;
    if (!document.load(path, error))
        return false;

    const QVector<PatchFile> files = parse(patchText, error);
    if (files.isEmpty())
        return false;

    QStringList merged;
    if (!apply(document.plainLines(), files, &merged, error))
        return false;

    if (createBackup) {
        const QString backupPath = path + QStringLiteral(".orig");
        QFile::remove(backupPath);
        if (!QFile::copy(path, backupPath)) {
            if (error)
                *error = QObject::tr("Cannot create backup file: %1").arg(backupPath);
            return false;
        }
    }

    document.setPlainLines(merged);
    document.setPath(path);
    return document.save(path, error);
}

} // namespace qwm
