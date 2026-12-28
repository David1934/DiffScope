// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "OfficeTextExtractor.h"

#include <QByteArray>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMap>
#include <QPair>
#include <QSet>
#include <QStringList>
#include <QVector>
#include <QXmlStreamReader>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace qwm {
namespace {

// ---------------------------------------------------------------------------
// 最小 ZIP 读取器（仅支持 stored / deflate，用于读取 OOXML 包内部文件）
// ---------------------------------------------------------------------------

quint16 readU16(const QByteArray& data, qsizetype offset)
{
    if (offset < 0 || offset >= data.size() || data.size() - offset < 2)
        return 0;
    const quint16 lo = quint16(uchar(data.at(offset)));
    const quint16 hi = quint16(uchar(data.at(offset + 1)));
    return quint16(lo | (hi << 8));
}

quint32 readU32(const QByteArray& data, qsizetype offset)
{
    if (offset < 0 || offset >= data.size() || data.size() - offset < 4)
        return 0;
    quint32 value = 0;
    for (int i = 0; i < 4; ++i)
        value |= quint32(uchar(data.at(offset + i))) << (8 * i);
    return value;
}

// RFC 1951 原始 deflate 解压：LSB 优先的位读取器。
class BitReader
{
public:
    BitReader(const unsigned char* data, qsizetype size)
        : m_data(data)
        , m_size(size)
    {
    }

    bool readBits(int count, quint32* value)
    {
        if (count <= 0) {
            *value = 0;
            return true;
        }
        while (m_bitCount < count) {
            if (m_pos >= m_size)
                return false;
            m_bitBuf |= quint32(m_data[m_pos++]) << m_bitCount;
            m_bitCount += 8;
        }
        *value = m_bitBuf & ((quint32(1) << count) - 1);
        m_bitBuf >>= count;
        m_bitCount -= count;
        return true;
    }

    // 对齐到字节边界并读入原始字节（用于 stored 块）。
    bool readRawBytes(unsigned char* dst, qsizetype count)
    {
        alignToByte();
        if (count < 0 || m_pos + count > m_size)
            return false;
        std::memcpy(dst, m_data + m_pos, size_t(count));
        m_pos += count;
        return true;
    }

private:
    void alignToByte()
    {
        const qsizetype wholeBytes = m_bitCount / 8;
        m_pos -= wholeBytes;
        m_bitBuf = 0;
        m_bitCount = 0;
    }

    const unsigned char* m_data = nullptr;
    qsizetype m_size = 0;
    qsizetype m_pos = 0;
    quint32 m_bitBuf = 0;
    int m_bitCount = 0;
};

// 规范 Huffman 表（puff 风格，逐位解码）。
struct HuffmanTable
{
    static constexpr int kMaxBits = 15;

    bool build(const QVector<int>& lengths)
    {
        for (int i = 0; i <= kMaxBits; ++i)
            count[i] = 0;
        for (int len : lengths) {
            if (len < 0 || len > kMaxBits)
                return false;
            ++count[len];
        }
        int left = 1;
        for (int len = 1; len <= kMaxBits; ++len) {
            left <<= 1;
            left -= count[len];
            if (left < 0)
                return false;
        }
        int offsets[kMaxBits + 1] = {};
        int total = 0;
        for (int len = 1; len <= kMaxBits; ++len) {
            offsets[len] = total;
            total += count[len];
        }
        symbols = QVector<int>(total, 0);
        for (int sym = 0; sym < lengths.size(); ++sym) {
            const int len = lengths.at(sym);
            if (len != 0)
                symbols[offsets[len]++] = sym;
        }
        return true;
    }

    int decode(BitReader& reader) const
    {
        int code = 0;
        int first = 0;
        int index = 0;
        for (int len = 1; len <= kMaxBits; ++len) {
            quint32 bit = 0;
            if (!reader.readBits(1, &bit))
                return -1;
            code |= int(bit);
            const int c = count[len];
            if (code - c < first) {
                const int symbolIndex = index + (code - first);
                if (symbolIndex >= 0 && symbolIndex < symbols.size())
                    return symbols.at(symbolIndex);
                return -1;
            }
            index += c;
            first = (first + c) << 1;
            code <<= 1;
        }
        return -1;
    }

    int count[kMaxBits + 1] = {};
    QVector<int> symbols;
};

bool inflateBlock(BitReader& reader, const HuffmanTable& litTable,
                  const HuffmanTable& distTable, QByteArray* output)
{
    static const int kLenBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27,
                                     31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const int kLenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
                                      3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const int kDistBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129,
                                      193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097,
                                      6145, 8193, 12289, 16385, 24577};
    static const int kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6,
                                       6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

    for (;;) {
        const int sym = litTable.decode(reader);
        if (sym < 0)
            return false;
        if (output->size() > 512 * 1024 * 1024)
            return false;
        if (sym < 256) {
            output->append(char(sym));
            continue;
        }
        if (sym == 256)
            return true;

        const int lenIndex = sym - 257;
        if (lenIndex < 0 || lenIndex >= 29)
            return false;
        quint32 extra = 0;
        if (kLenExtra[lenIndex] > 0
            && !reader.readBits(kLenExtra[lenIndex], &extra)) {
            return false;
        }
        const int length = kLenBase[lenIndex] + int(extra);

        const int distSym = distTable.decode(reader);
        if (distSym < 0 || distSym >= 30)
            return false;
        extra = 0;
        if (kDistExtra[distSym] > 0 && !reader.readBits(kDistExtra[distSym], &extra))
            return false;
        const int distance = kDistBase[distSym] + int(extra);
        if (distance <= 0 || distance > output->size())
            return false;
        // 逐字节复制以正确处理距离小于长度的重叠场景。
        for (int i = 0; i < length; ++i)
            output->append(output->at(output->size() - distance));
    }
}

bool inflateRaw(const QByteArray& input, qsizetype expectedSize, QByteArray* output,
                QString* error)
{
    if (expectedSize > 512 * 1024 * 1024) {
        if (error)
            *error = QStringLiteral("Invalid compressed entry size.");
        return false;
    }
    BitReader reader(reinterpret_cast<const unsigned char*>(input.constData()),
                     input.size());
    output->clear();
    if (expectedSize > 0)
        output->reserve(expectedSize);

    bool finalBlock = false;
    while (!finalBlock) {
        quint32 bfinal = 0;
        quint32 btype = 0;
        if (!reader.readBits(1, &bfinal) || !reader.readBits(2, &btype)) {
            if (error)
                *error = QStringLiteral("Truncated deflate stream.");
            return false;
        }
        finalBlock = (bfinal != 0);
        if (btype == 0) {
            // 无压缩块：4 字节长度/反码 + 原始数据。
            unsigned char header[4] = {};
            if (!reader.readRawBytes(header, 4)) {
                if (error)
                    *error = QStringLiteral("Truncated stored block.");
                return false;
            }
            const int length = int(header[0]) | (int(header[1]) << 8);
            const int inverse = int(header[2]) | (int(header[3]) << 8);
            if ((length ^ 0xFFFF) != inverse) {
                if (error)
                    *error = QStringLiteral("Corrupt stored block length.");
                return false;
            }
            const qsizetype oldSize = output->size();
            if (oldSize + length > 512 * 1024 * 1024) {
                if (error)
                    *error = QStringLiteral("Decompressed data too large.");
                return false;
            }
            output->resize(oldSize + length);
            if (!reader.readRawBytes(reinterpret_cast<unsigned char*>(output->data() + oldSize),
                                     length)) {
                if (error)
                    *error = QStringLiteral("Truncated stored block data.");
                return false;
            }
        } else if (btype == 1 || btype == 2) {
            QVector<int> litLengths;
            QVector<int> distLengths;
            if (btype == 1) {
                litLengths = QVector<int>(288, 0);
                for (int i = 0; i <= 143; ++i)
                    litLengths[i] = 8;
                for (int i = 144; i <= 255; ++i)
                    litLengths[i] = 9;
                for (int i = 256; i <= 279; ++i)
                    litLengths[i] = 7;
                for (int i = 280; i <= 287; ++i)
                    litLengths[i] = 8;
                distLengths = QVector<int>(32, 5);
            } else {
                quint32 hlit = 0;
                quint32 hdist = 0;
                quint32 hclen = 0;
                if (!reader.readBits(5, &hlit) || !reader.readBits(5, &hdist)
                    || !reader.readBits(4, &hclen)) {
                    if (error)
                        *error = QStringLiteral("Truncated dynamic block header.");
                    return false;
                }
                const int numLit = int(hlit) + 257;
                const int numDist = int(hdist) + 1;
                const int numCodeLen = int(hclen) + 4;
                if (numLit > 286 || numDist > 30) {
                    if (error)
                        *error = QStringLiteral("Invalid dynamic block header.");
                    return false;
                }
                static const int kOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5,
                                               11, 4, 12, 3, 13, 2, 14, 1, 15};
                QVector<int> codeLenLengths(19, 0);
                for (int i = 0; i < numCodeLen; ++i) {
                    quint32 value = 0;
                    if (!reader.readBits(3, &value)) {
                        if (error)
                            *error = QStringLiteral("Truncated code length table.");
                        return false;
                    }
                    codeLenLengths[kOrder[i]] = int(value);
                }
                HuffmanTable codeLenTable;
                if (!codeLenTable.build(codeLenLengths)) {
                    if (error)
                        *error = QStringLiteral("Invalid code length table.");
                    return false;
                }
                QVector<int> lengths(numLit + numDist, 0);
                int index = 0;
                while (index < numLit + numDist) {
                    const int sym = codeLenTable.decode(reader);
                    if (sym < 0) {
                        if (error)
                            *error = QStringLiteral("Invalid code length symbol.");
                        return false;
                    }
                    if (sym < 16) {
                        lengths[index++] = sym;
                        continue;
                    }
                    int value = 0;
                    int repeat = 0;
                    if (sym == 16) {
                        if (index == 0) {
                            if (error)
                                *error = QStringLiteral("Invalid repeat symbol.");
                            return false;
                        }
                        value = lengths.at(index - 1);
                        quint32 extra = 0;
                        if (!reader.readBits(2, &extra))
                            return false;
                        repeat = 3 + int(extra);
                    } else if (sym == 17) {
                        quint32 extra = 0;
                        if (!reader.readBits(3, &extra))
                            return false;
                        repeat = 3 + int(extra);
                    } else if (sym == 18) {
                        quint32 extra = 0;
                        if (!reader.readBits(7, &extra))
                            return false;
                        repeat = 11 + int(extra);
                    } else {
                        return false;
                    }
                    if (index + repeat > numLit + numDist) {
                        if (error)
                            *error = QStringLiteral("Invalid code length repeat.");
                        return false;
                    }
                    for (int k = 0; k < repeat; ++k)
                        lengths[index++] = value;
                }
                litLengths = lengths.mid(0, numLit);
                distLengths = lengths.mid(numLit, numDist);
            }
            HuffmanTable litTable;
            HuffmanTable distTable;
            if (!litTable.build(litLengths) || !distTable.build(distLengths)) {
                if (error)
                    *error = QStringLiteral("Invalid Huffman table.");
                return false;
            }
            if (!inflateBlock(reader, litTable, distTable, output)) {
                if (error)
                    *error = QStringLiteral("Corrupt deflate data.");
                return false;
            }
        } else {
            if (error)
                *error = QStringLiteral("Unsupported deflate block type.");
            return false;
        }
    }
    if (expectedSize >= 0 && output->size() != expectedSize) {
        if (error)
            *error = QStringLiteral("Unexpected uncompressed size.");
        return false;
    }
    return true;
}

struct ZipEntry
{
    quint16 method = 0;
    quint32 compressedSize = 0;
    quint32 uncompressedSize = 0;
    quint32 localOffset = 0;
};

class ZipArchive
{
public:
    bool open(const QString& path, QString* error)
    {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            if (error)
                *error = file.errorString();
            return false;
        }
        m_data = file.readAll();
        file.close();
        m_entries.clear();

        if (m_data.size() < 22) {
            if (error)
                *error = QStringLiteral("Not a valid Office document (ZIP) file.");
            return false;
        }
        qsizetype eocd = -1;
        const qsizetype minPos = qMax<qsizetype>(0, m_data.size() - 22 - 65535);
        for (qsizetype i = m_data.size() - 22; i >= minPos; --i) {
            if (m_data.at(i) == '\x50' && m_data.at(i + 1) == '\x4B'
                && m_data.at(i + 2) == '\x05' && m_data.at(i + 3) == '\x06') {
                eocd = i;
                break;
            }
        }
        if (eocd < 0) {
            if (error)
                *error = QStringLiteral("Not a valid Office document (ZIP) file.");
            return false;
        }
        const int entryCount = readU16(m_data, eocd + 10);
        qsizetype pos = qsizetype(readU32(m_data, eocd + 16));
        for (int i = 0; i < entryCount; ++i) {
            if (pos + 46 > m_data.size() || readU32(m_data, pos) != 0x02014b50)
                break;
            ZipEntry entry;
            entry.method = readU16(m_data, pos + 10);
            entry.compressedSize = readU32(m_data, pos + 20);
            entry.uncompressedSize = readU32(m_data, pos + 24);
            const int nameLen = readU16(m_data, pos + 28);
            const int extraLen = readU16(m_data, pos + 30);
            const int commentLen = readU16(m_data, pos + 32);
            entry.localOffset = readU32(m_data, pos + 42);
            if (pos + 46 + nameLen > m_data.size())
                break;
            const QString name = QString::fromUtf8(m_data.constData() + pos + 46, nameLen);
            m_entries.insert(name, entry);
            pos += 46 + nameLen + extraLen + commentLen;
        }
        if (m_entries.isEmpty()) {
            if (error)
                *error = QStringLiteral("Office document archive is empty.");
            return false;
        }
        return true;
    }

    bool contains(const QString& name) const { return m_entries.contains(name); }

    QStringList entryNames() const { return m_entries.keys(); }

    bool readEntry(const QString& name, QByteArray* data, QString* error) const
    {
        const auto it = m_entries.constFind(name);
        if (it == m_entries.constEnd()) {
            if (error)
                *error = QStringLiteral("Missing entry in Office document: %1").arg(name);
            return false;
        }
        const ZipEntry& entry = it.value();
        const qsizetype offset = qsizetype(entry.localOffset);
        if (offset + 30 > m_data.size() || readU32(m_data, offset) != 0x04034b50) {
            if (error)
                *error = QStringLiteral("Corrupt ZIP local header.");
            return false;
        }
        const int nameLen = readU16(m_data, offset + 26);
        const int extraLen = readU16(m_data, offset + 28);
        const qsizetype dataOffset = offset + 30 + nameLen + extraLen;
        const qsizetype compressedSize = qsizetype(entry.compressedSize);
        if (dataOffset + compressedSize > m_data.size()) {
            if (error)
                *error = QStringLiteral("Corrupt ZIP entry data.");
            return false;
        }
        const QByteArray compressed = m_data.mid(dataOffset, compressedSize);
        if (entry.method == 0) {
            if (data)
                *data = compressed;
            return true;
        }
        if (entry.method == 8)
            return inflateRaw(compressed, qsizetype(entry.uncompressedSize), data, error);
        if (error)
            *error = QStringLiteral("Unsupported ZIP compression method.");
        return false;
    }

private:
    QByteArray m_data;
    QHash<QString, ZipEntry> m_entries;
};

// ---------------------------------------------------------------------------
// Word（.docx）：从 word/document.xml 提取段落文字
// ---------------------------------------------------------------------------

QString extractDocxText(const QByteArray& xml)
{
    QStringList lines;
    QString line;
    bool inText = false;
    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement()) {
            const QString name = reader.name().toString();
            if (name == QLatin1String("t")) {
                inText = true;
            } else if (name == QLatin1String("tab")) {
                line.append(QLatin1Char('\t'));
            } else if (name == QLatin1String("br") || name == QLatin1String("cr")) {
                lines.append(line);
                line.clear();
            }
        } else if (reader.isEndElement()) {
            const QString name = reader.name().toString();
            if (name == QLatin1String("t")) {
                inText = false;
            } else if (name == QLatin1String("p")) {
                lines.append(line);
                line.clear();
            }
        } else if (reader.isCharacters() && inText) {
            line.append(reader.text());
        }
    }
    if (!line.isEmpty())
        lines.append(line);
    while (!lines.isEmpty() && lines.last().isEmpty())
        lines.removeLast();
    return lines.join(QLatin1Char('\n'));
}

// ---------------------------------------------------------------------------
// Excel（.xlsx）：共享字符串表 + 各工作表单元格文本
// ---------------------------------------------------------------------------

QStringList readSharedStrings(const ZipArchive& zip)
{
    QStringList strings;
    QByteArray xml;
    if (!zip.contains(QStringLiteral("xl/sharedStrings.xml"))
        || !zip.readEntry(QStringLiteral("xl/sharedStrings.xml"), &xml, nullptr)) {
        return strings;
    }
    QXmlStreamReader reader(xml);
    QString current;
    bool inSi = false;
    bool inText = false;
    bool inPhonetic = false;
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement()) {
            const QString name = reader.name().toString();
            if (name == QLatin1String("si")) {
                inSi = true;
                current.clear();
            } else if (name == QLatin1String("rPh")) {
                inPhonetic = true;
            } else if (name == QLatin1String("t") && inSi && !inPhonetic) {
                inText = true;
            }
        } else if (reader.isEndElement()) {
            const QString name = reader.name().toString();
            if (name == QLatin1String("t")) {
                inText = false;
            } else if (name == QLatin1String("rPh")) {
                inPhonetic = false;
            } else if (name == QLatin1String("si")) {
                strings.append(current);
                inSi = false;
            }
        } else if (reader.isCharacters() && inText) {
            current.append(reader.text());
        }
    }
    return strings;
}

struct SheetRef
{
    QString name;
    QString entryPath;
};

QVector<SheetRef> readSheetRefs(const ZipArchive& zip)
{
    QVector<SheetRef> sheets;
    QHash<QString, QString> relationships;

    QByteArray relsXml;
    if (zip.contains(QStringLiteral("xl/_rels/workbook.xml.rels"))
        && zip.readEntry(QStringLiteral("xl/_rels/workbook.xml.rels"), &relsXml, nullptr)) {
        QXmlStreamReader reader(relsXml);
        while (!reader.atEnd()) {
            reader.readNext();
            if (!reader.isStartElement()
                || reader.name().toString() != QLatin1String("Relationship")) {
                continue;
            }
            QString id;
            QString target;
            for (const QXmlStreamAttribute& attribute : reader.attributes()) {
                const QString attrName = attribute.name().toString();
                if (attrName == QLatin1String("Id"))
                    id = attribute.value().toString();
                else if (attrName == QLatin1String("Target"))
                    target = attribute.value().toString();
            }
            if (id.isEmpty() || target.isEmpty())
                continue;
            QString resolved = target;
            if (resolved.startsWith(QLatin1Char('/')))
                resolved.remove(0, 1);
            else
                resolved = QStringLiteral("xl/") + resolved;
            while (resolved.contains(QStringLiteral("xl/../")))
                resolved.remove(QStringLiteral("xl/../"));
            relationships.insert(id, resolved);
        }
    }

    QByteArray workbookXml;
    if (zip.contains(QStringLiteral("xl/workbook.xml"))
        && zip.readEntry(QStringLiteral("xl/workbook.xml"), &workbookXml, nullptr)) {
        QXmlStreamReader reader(workbookXml);
        while (!reader.atEnd()) {
            reader.readNext();
            if (!reader.isStartElement()
                || reader.name().toString() != QLatin1String("sheet")) {
                continue;
            }
            QString name;
            QString relId;
            for (const QXmlStreamAttribute& attribute : reader.attributes()) {
                const QString attrName = attribute.name().toString();
                if (attrName == QLatin1String("name"))
                    name = attribute.value().toString();
                else if (attrName == QLatin1String("id"))
                    relId = attribute.value().toString();
            }
            const QString target = relationships.value(relId);
            if (!target.isEmpty() && zip.contains(target))
                sheets.append(SheetRef{name.isEmpty() ? target : name, target});
        }
    }

    if (sheets.isEmpty()) {
        // 兜底：按文件名顺序枚举工作表。
        QStringList names = zip.entryNames();
        names.sort();
        for (const QString& name : names) {
            if (name.startsWith(QStringLiteral("xl/worksheets/"))
                && name.endsWith(QStringLiteral(".xml"))
                && !name.contains(QStringLiteral("/_rels/"))) {
                sheets.append(SheetRef{QFileInfo(name).completeBaseName(), name});
            }
        }
    }
    return sheets;
}

int columnFromCellRef(const QString& ref)
{
    int column = 0;
    for (const QChar ch : ref) {
        if (!ch.isLetter())
            break;
        column = column * 26 + (ch.toUpper().unicode() - 'A' + 1);
    }
    return column > 0 ? column - 1 : 0;
}

QStringList extractSheetRows(const QByteArray& xml, const QStringList& sharedStrings)
{
    QStringList lines;
    QMap<int, QString> rowCells;
    QXmlStreamReader reader(xml);
    bool inCell = false;
    bool inValue = false;
    bool inText = false;
    bool inFormula = false;
    QString cellType;
    QString cellText;
    QString formula;
    int cellColumn = 0;
    int lastColumn = -1;

    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement()) {
            const QString name = reader.name().toString();
            if (name == QLatin1String("row")) {
                rowCells.clear();
                lastColumn = -1;
            } else if (name == QLatin1String("c")) {
                inCell = true;
                cellType.clear();
                cellText.clear();
                formula.clear();
                cellColumn = lastColumn + 1;
                for (const QXmlStreamAttribute& attribute : reader.attributes()) {
                    const QString attrName = attribute.name().toString();
                    if (attrName == QLatin1String("r"))
                        cellColumn = columnFromCellRef(attribute.value().toString());
                    else if (attrName == QLatin1String("t"))
                        cellType = attribute.value().toString();
                }
                lastColumn = cellColumn;
            } else if (inCell && name == QLatin1String("v")) {
                inValue = true;
            } else if (inCell && name == QLatin1String("t")) {
                inText = true;
            } else if (inCell && name == QLatin1String("f")) {
                inFormula = true;
            }
        } else if (reader.isEndElement()) {
            const QString name = reader.name().toString();
            if (name == QLatin1String("v")) {
                inValue = false;
            } else if (name == QLatin1String("t")) {
                inText = false;
            } else if (name == QLatin1String("f")) {
                inFormula = false;
            } else if (name == QLatin1String("c") && inCell) {
                inCell = false;
                QString value;
                if (cellType == QLatin1String("s")) {
                    const int index = cellText.trimmed().toInt();
                    value = sharedStrings.value(index);
                } else if (cellType == QLatin1String("b")) {
                    value = cellText.trimmed() == QLatin1String("1")
                                ? QStringLiteral("TRUE")
                                : QStringLiteral("FALSE");
                } else {
                    // inlineStr / str / 数值 / 错误值均直接使用文本。
                    value = cellText;
                }
                if (value.isEmpty() && !formula.isEmpty())
                    value = QLatin1Char('=') + formula;
                if (!value.isEmpty())
                    rowCells.insert(cellColumn, value);
            } else if (name == QLatin1String("row")) {
                if (!rowCells.isEmpty()) {
                    const int firstColumn = rowCells.firstKey();
                    const int last = rowCells.lastKey();
                    QString line;
                    for (int column = firstColumn; column <= last; ++column) {
                        if (column > firstColumn)
                            line.append(QLatin1Char('\t'));
                        line.append(rowCells.value(column));
                    }
                    lines.append(line);
                }
            }
        } else if (reader.isCharacters()) {
            if (inValue || inText)
                cellText.append(reader.text());
            else if (inFormula)
                formula.append(reader.text());
        }
    }
    return lines;
}

bool extractXlsxText(const ZipArchive& zip, QString* result, QString* error)
{
    const QStringList sharedStrings = readSharedStrings(zip);
    const QVector<SheetRef> sheets = readSheetRefs(zip);
    if (sheets.isEmpty()) {
        if (error)
            *error = QStringLiteral("No worksheets found in the workbook.");
        return false;
    }
    QString output;
    for (int i = 0; i < sheets.size(); ++i) {
        QByteArray xml;
        if (!zip.readEntry(sheets.at(i).entryPath, &xml, error))
            return false;
        const QStringList rows = extractSheetRows(xml, sharedStrings);
        if (i > 0)
            output.append(QLatin1Char('\n'));
        output.append(QStringLiteral("[Sheet: %1]").arg(sheets.at(i).name));
        if (!rows.isEmpty()) {
            output.append(QLatin1Char('\n'));
            output.append(rows.join(QLatin1Char('\n')));
        }
        output.append(QLatin1Char('\n'));
    }
    while (output.endsWith(QLatin1Char('\n')))
        output.chop(1);
    if (result)
        *result = output;
    return true;
}


// ---------------------------------------------------------------------------
// OLE2 复合文档（Compound File Binary）读取器：用于旧版 .doc / .xls
// ---------------------------------------------------------------------------

double readDoubleLE(const QByteArray& data, qsizetype offset)
{
    const quint64 bits = quint64(readU32(data, offset))
                         | (quint64(readU32(data, offset + 4)) << 32);
    double value = 0.0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// Windows-1252 单字节到 Unicode 的映射（仅 0x80-0x9F 与 Latin-1 不同）。
QChar cp1252Char(uchar byte)
{
    static const ushort kMap[32] = {
        0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
        0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
        0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
        0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178
    };
    if (byte >= 0x80 && byte <= 0x9F)
        return QChar(kMap[byte - 0x80]);
    return QChar(ushort(byte));
}

class CompoundFile
{
public:
    bool open(const QString& path, QString* error)
    {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            if (error)
                *error = file.errorString();
            return false;
        }
        m_data = file.readAll();
        file.close();

        static const unsigned char kSignature[8] = {0xD0, 0xCF, 0x11, 0xE0,
                                                    0xA1, 0xB1, 0x1A, 0xE1};
        if (m_data.size() < 512
            || std::memcmp(m_data.constData(), kSignature, 8) != 0) {
            if (error)
                *error = QStringLiteral("Not a valid OLE2 compound document.");
            return false;
        }
        const quint16 sectorShift = readU16(m_data, 30);
        const quint16 miniSectorShift = readU16(m_data, 32);
        if (sectorShift < 9 || sectorShift > 12 || miniSectorShift != 6) {
            if (error)
                *error = QStringLiteral("Unsupported OLE2 sector size.");
            return false;
        }
        m_sectorSize = 1 << sectorShift;
        m_miniSectorSize = 1 << miniSectorShift;
        m_miniCutoff = readU32(m_data, 56);
        const quint32 numFatSectors = readU32(m_data, 44);
        const quint32 firstDirSector = readU32(m_data, 48);
        const quint32 firstMiniFatSector = readU32(m_data, 60);
        const quint32 numMiniFatSectors = readU32(m_data, 64);
        const quint32 firstDifatSector = readU32(m_data, 68);
        const quint32 numDifatSectors = readU32(m_data, 72);

        // 1) 收集 FAT 扇区编号（前 109 个在头部 DIFAT，其余在 DIFAT 扇区中）。
        QVector<quint32> fatSectors;
        for (int i = 0; i < 109; ++i) {
            const quint32 sector = readU32(m_data, 76 + i * 4);
            if (sector >= 0xFFFFFFFC)
                continue;
            fatSectors.append(sector);
        }
        quint32 difatSector = firstDifatSector;
        for (quint32 i = 0; i < numDifatSectors && difatSector < 0xFFFFFFFC; ++i) {
            const QByteArray sectorData = readSector(difatSector);
            if (sectorData.size() < m_sectorSize)
                break;
            const int entriesPerSector = m_sectorSize / 4 - 1;
            for (int j = 0; j < entriesPerSector; ++j) {
                const quint32 sector = readU32(sectorData, j * 4);
                if (sector < 0xFFFFFFFC)
                    fatSectors.append(sector);
            }
            difatSector = readU32(sectorData, entriesPerSector * 4);
        }
        if (numFatSectors > 0 && fatSectors.size() > int(numFatSectors))
            fatSectors.resize(int(numFatSectors));

        // 2) 构建 FAT 表。
        m_fat.clear();
        for (quint32 fatSector : fatSectors) {
            const QByteArray sectorData = readSector(fatSector);
            if (sectorData.size() < m_sectorSize)
                continue;
            const int count = m_sectorSize / 4;
            for (int i = 0; i < count; ++i)
                m_fat.append(readU32(sectorData, i * 4));
        }

        // 3) 构建 MiniFAT 表。
        m_miniFat.clear();
        if (firstMiniFatSector < 0xFFFFFFFC && numMiniFatSectors > 0) {
            QByteArray miniFatData;
            quint32 sector = firstMiniFatSector;
            int guard = 0;
            while (sector < 0xFFFFFFFC && guard++ < int(numMiniFatSectors) + 1) {
                const QByteArray sectorData = readSector(sector);
                if (sectorData.size() < m_sectorSize)
                    break;
                miniFatData.append(sectorData);
                sector = fatNext(sector);
            }
            const int count = int(miniFatData.size() / 4);
            for (int i = 0; i < count; ++i)
                m_miniFat.append(readU32(miniFatData, i * 4));
        }

        // 4) 读取目录流并建立目录项表。
        QByteArray directoryData;
        quint32 dirSector = firstDirSector;
        int guard = 0;
        while (dirSector < 0xFFFFFFFC && guard++ < m_fat.size() + 2) {
            const QByteArray sectorData = readSector(dirSector);
            if (sectorData.size() < m_sectorSize)
                break;
            directoryData.append(sectorData);
            dirSector = fatNext(dirSector);
        }
        m_entries.clear();
        m_rootStart = 0xFFFFFFFE;
        m_rootSize = 0;
        for (qsizetype offset = 0; offset + 128 <= directoryData.size(); offset += 128) {
            const quint8 type = uchar(directoryData.at(offset + 66));
            if (type != 1 && type != 2 && type != 5)
                continue;
            const int nameLen = readU16(directoryData, offset + 64);
            QString name;
            if (nameLen >= 2 && nameLen <= 64) {
                const int chars = qMin((nameLen - 2) / 2, 31);
                for (int i = 0; i < chars; ++i) {
                    const ushort ch = readU16(directoryData, offset + i * 2);
                    if (ch == 0)
                        break;
                    name.append(QChar(ch));
                }
            }
            const quint32 startSector = readU32(directoryData, offset + 116);
            quint64 size = readU32(directoryData, offset + 120);
            if (m_sectorSize != 512)
                size |= quint64(readU32(directoryData, offset + 124)) << 32;
            if (type == 5) {
                m_rootStart = startSector;
                m_rootSize = size;
                continue;
            }
            if (type == 2 && !name.isEmpty()) {
                DirEntry entry;
                entry.name = name;
                entry.startSector = startSector;
                entry.size = size;
                const QString key = name.toLower();
                if (!m_entries.contains(key))
                    m_entries.insert(key, entry);
            }
        }
        // 5) 读取 mini stream（根目录项指向的常规扇区链）。
        m_miniStream.clear();
        if (m_rootStart < 0xFFFFFFFC && m_rootSize > 0)
            m_miniStream = readRegularChain(m_rootStart, m_rootSize);
        return true;
    }

    bool readStream(const QString& name, QByteArray* data, QString* error) const
    {
        const auto it = m_entries.constFind(name.toLower());
        if (it == m_entries.constEnd()) {
            if (error)
                *error = QStringLiteral("Missing stream in compound document: %1").arg(name);
            return false;
        }
        const DirEntry& entry = it.value();
        if (entry.size == 0) {
            if (data)
                data->clear();
            return true;
        }
        if (data) {
            if (entry.size < m_miniCutoff)
                *data = readMiniChain(entry.startSector, entry.size);
            else
                *data = readRegularChain(entry.startSector, entry.size);
        }
        return true;
    }

private:
    struct DirEntry
    {
        QString name;
        quint32 startSector = 0;
        quint64 size = 0;
    };

    QByteArray readSector(quint32 sector) const
    {
        if (sector >= 0xFFFFFFFC)
            return QByteArray();
        const qsizetype offset = (qsizetype(sector) + 1) * m_sectorSize;
        if (offset < 0 || offset + m_sectorSize > m_data.size())
            return QByteArray();
        return m_data.mid(offset, m_sectorSize);
    }

    quint32 fatNext(quint32 sector) const
    {
        if (sector >= 0xFFFFFFFC || qsizetype(sector) >= m_fat.size())
            return 0xFFFFFFFE;
        return m_fat.at(int(sector));
    }

    QByteArray readRegularChain(quint32 startSector, quint64 size) const
    {
        if (size > 512ULL * 1024 * 1024)
            size = 512ULL * 1024 * 1024;
        QByteArray out;
        out.reserve(qsizetype(size));
        quint32 sector = startSector;
        int guard = 0;
        const int maxSectors = int(m_data.size() / m_sectorSize) + 2;
        while (sector < 0xFFFFFFFC && out.size() < qsizetype(size)
               && guard++ < maxSectors) {
            const QByteArray sectorData = readSector(sector);
            if (sectorData.isEmpty())
                break;
            out.append(sectorData);
            sector = fatNext(sector);
        }
        if (out.size() > qsizetype(size))
            out.truncate(qsizetype(size));
        return out;
    }

    QByteArray readMiniChain(quint32 startSector, quint64 size) const
    {
        QByteArray out;
        out.reserve(qsizetype(size));
        quint32 sector = startSector;
        int guard = 0;
        const int maxSectors = int(m_miniFat.size()) + 2;
        while (sector < 0xFFFFFFFC && out.size() < qsizetype(size)
               && guard++ < maxSectors) {
            const qsizetype offset = qsizetype(sector) * m_miniSectorSize;
            if (offset < 0 || offset + m_miniSectorSize > m_miniStream.size())
                break;
            out.append(m_miniStream.mid(offset, m_miniSectorSize));
            if (qsizetype(sector) >= m_miniFat.size())
                break;
            sector = m_miniFat.at(int(sector));
        }
        if (out.size() > qsizetype(size))
            out.truncate(qsizetype(size));
        return out;
    }

    QByteArray m_data;
    int m_sectorSize = 512;
    int m_miniSectorSize = 64;
    quint32 m_miniCutoff = 4096;
    QVector<quint32> m_fat;
    QVector<quint32> m_miniFat;
    QByteArray m_miniStream;
    quint32 m_rootStart = 0xFFFFFFFE;
    quint64 m_rootSize = 0;
    QHash<QString, DirEntry> m_entries;
};

// ---------------------------------------------------------------------------
// Word 97-2003（.doc）：FIB + 分片表（CLX / PlcPcd）
// ---------------------------------------------------------------------------

QString cleanWordBinaryText(const QString& raw)
{
    QString out;
    out.reserve(raw.size());
    bool inField = false;
    for (const QChar ch : raw) {
        const ushort c = ch.unicode();
        if (c == 0x13) {
            inField = true;
            continue;
        }
        if (c == 0x14) {
            inField = false;
            continue;
        }
        if (c == 0x15)
            continue;
        if (inField)
            continue;
        switch (c) {
        case 0x0D:
        case 0x0B:
        case 0x0C:
            out.append(QLatin1Char('\n'));
            break;
        case 0x07:
        case 0x09:
            out.append(QLatin1Char('\t'));
            break;
        case 0x1E:
        case 0x1F:
            out.append(QLatin1Char('-'));
            break;
        case 0x00:
        case 0x01:
        case 0x02:
        case 0x05:
        case 0x08:
            break;
        default:
            if (c < 0x20 && c != 0x0A)
                break;
            out.append(ch);
            break;
        }
    }
    QStringList lines = out.split(QLatin1Char('\n'));
    while (!lines.isEmpty() && lines.last().trimmed().isEmpty())
        lines.removeLast();
    return lines.join(QLatin1Char('\n'));
}

bool extractDocText(const QByteArray& wordDoc, const QByteArray& tableStream,
                    QString* result, QString* error)
{
    if (wordDoc.size() < 32) {
        if (error)
            *error = QStringLiteral("Not a valid Word document stream.");
        return false;
    }
    const quint16 flags = readU16(wordDoc, 10);
    if (flags & 0x0100) {
        if (error)
            *error = QStringLiteral("Encrypted Word documents are not supported.");
        return false;
    }
    const quint16 nFib = readU16(wordDoc, 2);

    QString raw;
    bool parsed = false;
    if (nFib >= 0x00C1 && wordDoc.size() >= 0x01AA && !tableStream.isEmpty()) {
        const quint32 ccpText = readU32(wordDoc, 0x004C);
        const quint32 fcClx = readU32(wordDoc, 0x01A2);
        const quint32 lcbClx = readU32(wordDoc, 0x01A6);
        if (lcbClx > 0 && qsizetype(fcClx) + qsizetype(lcbClx) <= tableStream.size()) {
            qsizetype pos = qsizetype(fcClx);
            const qsizetype end = qsizetype(fcClx) + qsizetype(lcbClx);
            // 跳过可选的 Prc 结构，定位到 Pcdt（0x02）。
            while (pos < end && uchar(tableStream.at(pos)) == 0x01) {
                if (pos + 3 > end)
                    break;
                const int cbGrpprl = readU16(tableStream, pos + 1);
                pos += 3 + cbGrpprl;
            }
            if (pos + 5 <= end && uchar(tableStream.at(pos)) == 0x02) {
                const quint32 lcb = readU32(tableStream, pos + 1);
                const qsizetype plcStart = pos + 5;
                if (lcb >= 4 && plcStart + qsizetype(lcb) <= end) {
                    const int pieces = int((lcb - 4) / 12);
                    const qsizetype cpOffset = plcStart;
                    const qsizetype pcdOffset = plcStart + qsizetype(pieces + 1) * 4;
                    for (int i = 0; i < pieces; ++i) {
                        const quint32 cpStart = readU32(tableStream, cpOffset + qsizetype(i) * 4);
                        const quint32 cpEnd = readU32(tableStream, cpOffset + qsizetype(i + 1) * 4);
                        if (cpStart >= ccpText)
                            break;
                        const quint32 endCp = qMin(cpEnd, ccpText);
                        if (endCp <= cpStart)
                            continue;
                        const int count = int(endCp - cpStart);
                        const qsizetype pcd = pcdOffset + qsizetype(i) * 8;
                        const quint32 fcRaw = readU32(tableStream, pcd + 2);
                        const bool compressed = (fcRaw & 0x40000000U) != 0;
                        const quint32 fc = fcRaw & 0x3FFFFFFFU;
                        if (compressed) {
                            const qsizetype byteOffset = qsizetype(fc / 2);
                            for (int k = 0; k < count; ++k) {
                                const qsizetype at = byteOffset + k;
                                if (at >= wordDoc.size())
                                    break;
                                raw.append(cp1252Char(uchar(wordDoc.at(at))));
                            }
                        } else {
                            const qsizetype byteOffset = qsizetype(fc);
                            for (int k = 0; k < count; ++k) {
                                const qsizetype at = byteOffset + qsizetype(k) * 2;
                                if (at + 1 >= wordDoc.size())
                                    break;
                                raw.append(QChar(readU16(wordDoc, at)));
                            }
                        }
                    }
                    parsed = true;
                }
            }
        }
    }
    if (!parsed && nFib < 0x00C1) {
        // Word 6/95 等旧格式：正文为 fcMin..fcMac 的 8 位文本。
        const quint32 fcMin = readU32(wordDoc, 24);
        const quint32 fcMac = readU32(wordDoc, 28);
        if (fcMin < fcMac && qsizetype(fcMac) <= wordDoc.size()) {
            for (qsizetype at = fcMin; at < qsizetype(fcMac); ++at)
                raw.append(cp1252Char(uchar(wordDoc.at(at))));
            parsed = true;
        }
    }
    if (!parsed) {
        if (error)
            *error = QStringLiteral("Unsupported or corrupt Word document.");
        return false;
    }
    if (result)
        *result = cleanWordBinaryText(raw);
    return true;
}

// ---------------------------------------------------------------------------
// Excel 97-2003（.xls）：BIFF 记录流
// ---------------------------------------------------------------------------

struct BiffRecord
{
    quint16 id = 0;
    QByteArray data;
};

bool isBiffBof(quint16 id)
{
    return id == 0x0809 || id == 0x0409 || id == 0x0209 || id == 0x0009;
}

// 在 SST / LABEL / STRING 等记录及其 CONTINUE 记录之间读取 BIFF 字符串。
class BiffStringReader
{
public:
    explicit BiffStringReader(const QVector<QByteArray>& chunks, qsizetype firstOffset = 0)
        : m_chunks(chunks)
        , m_pos(firstOffset)
    {
    }

    bool readByte(uchar* out)
    {
        advanceEmptyChunks();
        if (m_chunk >= m_chunks.size())
            return false;
        *out = uchar(m_chunks.at(m_chunk).at(m_pos++));
        return true;
    }

    bool readU16(quint16* out)
    {
        uchar lo = 0;
        uchar hi = 0;
        if (!readByte(&lo) || !readByte(&hi))
            return false;
        *out = quint16(lo | (hi << 8));
        return true;
    }

    bool readU32(quint32* out)
    {
        uchar b[4] = {};
        for (int i = 0; i < 4; ++i) {
            if (!readByte(&b[i]))
                return false;
        }
        *out = quint32(b[0]) | (quint32(b[1]) << 8) | (quint32(b[2]) << 16)
               | (quint32(b[3]) << 24);
        return true;
    }

    // 读取字符数据；若跨 CONTINUE 记录，新记录首字节为新的编码标志 grbit。
    bool readChars(int count, bool highByte, QString* out)
    {
        int remaining = count;
        while (remaining > 0) {
            if (m_chunk >= m_chunks.size())
                return false;
            const QByteArray& chunk = m_chunks.at(m_chunk);
            if (m_pos >= chunk.size()) {
                ++m_chunk;
                m_pos = 0;
                if (m_chunk >= m_chunks.size())
                    return false;
                uchar grbit = 0;
                if (!readByte(&grbit))
                    return false;
                highByte = (grbit & 0x01) != 0;
                continue;
            }
            const int bytesPerChar = highByte ? 2 : 1;
            const int availableBytes = int(chunk.size() - m_pos);
            const int charsAvailable = availableBytes / bytesPerChar;
            if (charsAvailable <= 0) {
                m_pos = chunk.size();
                continue;
            }
            const int take = qMin(remaining, charsAvailable);
            if (highByte) {
                for (int i = 0; i < take; ++i) {
                    const uchar lo = uchar(chunk.at(m_pos));
                    const uchar hi = uchar(chunk.at(m_pos + 1));
                    out->append(QChar(ushort(lo | (hi << 8))));
                    m_pos += 2;
                }
            } else {
                for (int i = 0; i < take; ++i)
                    out->append(cp1252Char(uchar(chunk.at(m_pos++))));
            }
            remaining -= take;
        }
        return true;
    }

    void skip(qint64 count)
    {
        while (count > 0 && m_chunk < m_chunks.size()) {
            const QByteArray& chunk = m_chunks.at(m_chunk);
            const qint64 available = chunk.size() - m_pos;
            if (available <= 0) {
                ++m_chunk;
                m_pos = 0;
                continue;
            }
            const qint64 take = qMin(count, available);
            m_pos += qsizetype(take);
            count -= take;
        }
    }

private:
    void advanceEmptyChunks()
    {
        while (m_chunk < m_chunks.size() && m_pos >= m_chunks.at(m_chunk).size()) {
            ++m_chunk;
            m_pos = 0;
        }
    }

    QVector<QByteArray> m_chunks;
    int m_chunk = 0;
    qsizetype m_pos = 0;
};

bool readBiffString(BiffStringReader& reader, int version, QString* out)
{
    quint16 cch = 0;
    if (!reader.readU16(&cch))
        return false;
    bool highByte = false;
    if (version >= 8) {
        uchar grbit = 0;
        if (!reader.readByte(&grbit))
            return false;
        highByte = (grbit & 0x01) != 0;
    }
    out->clear();
    out->reserve(cch);
    return reader.readChars(int(cch), highByte, out);
}

QVector<QByteArray> gatherContinuation(const QVector<BiffRecord>& records, int* index)
{
    QVector<QByteArray> chunks;
    chunks.append(records.at(*index).data);
    while (*index + 1 < records.size() && records.at(*index + 1).id == 0x003C) {
        ++(*index);
        chunks.append(records.at(*index).data);
    }
    return chunks;
}

QStringList parseSstRecords(const QVector<QByteArray>& chunks)
{
    QStringList strings;
    BiffStringReader reader(chunks);
    quint32 total = 0;
    quint32 unique = 0;
    if (!reader.readU32(&total) || !reader.readU32(&unique))
        return strings;
    for (quint32 i = 0; i < unique; ++i) {
        quint16 cch = 0;
        uchar grbit = 0;
        if (!reader.readU16(&cch) || !reader.readByte(&grbit))
            break;
        const bool highByte = (grbit & 0x01) != 0;
        const bool ext = (grbit & 0x04) != 0;
        const bool rich = (grbit & 0x08) != 0;
        quint16 runs = 0;
        quint32 extSize = 0;
        if (rich && !reader.readU16(&runs))
            break;
        if (ext && !reader.readU32(&extSize))
            break;
        QString value;
        value.reserve(cch);
        if (!reader.readChars(int(cch), highByte, &value))
            break;
        strings.append(value);
        if (rich)
            reader.skip(qint64(runs) * 4);
        if (ext)
            reader.skip(qint64(extSize));
    }
    return strings;
}

QString parseBoundsheetName(const QByteArray& data, int version)
{
    if (data.size() < 7)
        return QString();
    int pos = 7;
    bool highByte = false;
    if (version >= 8) {
        if (data.size() < 8)
            return QString();
        highByte = (uchar(data.at(7)) & 0x01) != 0;
        pos = 8;
    }
    const int cch = uchar(data.at(6));
    QString name;
    for (int i = 0; i < cch; ++i) {
        if (highByte) {
            if (pos + 1 >= data.size())
                break;
            name.append(QChar(readU16(data, pos)));
            pos += 2;
        } else {
            if (pos >= data.size())
                break;
            name.append(cp1252Char(uchar(data.at(pos++))));
        }
    }
    return name;
}

QString formatExcelNumber(double value)
{
    if (!std::isfinite(value))
        return QString();
    if (std::fabs(value) < 9.0e15 && value == std::floor(value))
        return QString::number(qint64(value));
    return QString::number(value, 'g', 15);
}

double decodeRk(quint32 rk)
{
    double value = 0.0;
    if (rk & 0x02) {
        value = double(qint32(rk) >> 2);
    } else {
        const quint64 bits = quint64(rk & 0xFFFFFFFCU) << 32;
        std::memcpy(&value, &bits, sizeof(value));
    }
    if (rk & 0x01)
        value /= 100.0;
    return value;
}

QString excelErrorText(uchar code)
{
    switch (code) {
    case 0x00:
        return QStringLiteral("#NULL!");
    case 0x07:
        return QStringLiteral("#DIV/0!");
    case 0x0F:
        return QStringLiteral("#VALUE!");
    case 0x17:
        return QStringLiteral("#REF!");
    case 0x1D:
        return QStringLiteral("#NAME?");
    case 0x24:
        return QStringLiteral("#NUM!");
    case 0x2A:
        return QStringLiteral("#N/A");
    default:
        return QString();
    }
}

QStringList buildSheetLines(const QMap<int, QMap<int, QString>>& cells)
{
    QStringList lines;
    for (auto rowIt = cells.constBegin(); rowIt != cells.constEnd(); ++rowIt) {
        const QMap<int, QString>& rowCells = rowIt.value();
        if (rowCells.isEmpty())
            continue;
        const int firstColumn = rowCells.firstKey();
        const int lastColumn = rowCells.lastKey();
        QString line;
        for (int column = firstColumn; column <= lastColumn; ++column) {
            if (column > firstColumn)
                line.append(QLatin1Char('\t'));
            line.append(rowCells.value(column));
        }
        lines.append(line);
    }
    return lines;
}

bool extractXlsText(const QByteArray& workbook, QString* result, QString* error)
{
    QVector<BiffRecord> records;
    qsizetype pos = 0;
    while (pos + 4 <= workbook.size()) {
        BiffRecord record;
        record.id = readU16(workbook, pos);
        const int length = readU16(workbook, pos + 2);
        pos += 4;
        if (pos + length > workbook.size())
            break;
        record.data = workbook.mid(pos, length);
        records.append(record);
        pos += length;
    }
    if (records.isEmpty()) {
        if (error)
            *error = QStringLiteral("Not a valid Excel workbook stream.");
        return false;
    }

    int version = 8;
    QStringList sheetNames;
    QStringList sharedStrings;
    QVector<QMap<int, QMap<int, QString>>> sheetCells;

    int index = 0;
    if (index < records.size() && isBiffBof(records.at(index).id)) {
        const QByteArray& bof = records.at(index).data;
        version = (bof.size() >= 2 && readU16(bof, 0) == 0x0600) ? 8 : 5;
        ++index;
    }
    // 工作簿全局子流：收集 SST 与工作表名称。
    while (index < records.size()) {
        const BiffRecord& record = records.at(index);
        if (record.id == 0x000A) { // EOF
            ++index;
            break;
        }
        if (record.id == 0x00FC) { // SST
            const QVector<QByteArray> chunks = gatherContinuation(records, &index);
            sharedStrings = parseSstRecords(chunks);
        } else if (record.id == 0x0085) { // BOUNDSHEET
            sheetNames.append(parseBoundsheetName(record.data, version));
        }
        ++index;
    }

    // 逐个工作表子流提取单元格文本。
    while (index < records.size()) {
        const BiffRecord& record = records.at(index);
        if (!isBiffBof(record.id)) {
            ++index;
            continue;
        }
        ++index;
        QMap<int, QMap<int, QString>> cells;
        int pendingStringRow = -1;
        int pendingStringCol = -1;
        while (index < records.size()) {
            const BiffRecord& rec = records.at(index);
            if (rec.id == 0x000A) { // EOF
                ++index;
                break;
            }
            const QByteArray& d = rec.data;
            switch (rec.id) {
            case 0x00FD: { // LABELSST
                if (d.size() >= 10) {
                    const int row = readU16(d, 0);
                    const int col = readU16(d, 2);
                    const quint32 isst = readU32(d, 6);
                    const QString value = sharedStrings.value(int(isst));
                    if (!value.isEmpty())
                        cells[row].insert(col, value);
                }
                break;
            }
            case 0x0204:   // LABEL
            case 0x00D6: { // RSTRING
                if (d.size() >= 6) {
                    const int row = readU16(d, 0);
                    const int col = readU16(d, 2);
                    const QVector<QByteArray> chunks = gatherContinuation(records, &index);
                    BiffStringReader reader(chunks, 6);
                    QString value;
                    if (readBiffString(reader, version, &value) && !value.isEmpty())
                        cells[row].insert(col, value);
                }
                break;
            }
            case 0x0203: { // NUMBER
                if (d.size() >= 14) {
                    const int row = readU16(d, 0);
                    const int col = readU16(d, 2);
                    const QString value = formatExcelNumber(readDoubleLE(d, 6));
                    if (!value.isEmpty())
                        cells[row].insert(col, value);
                }
                break;
            }
            case 0x027E: { // RK
                if (d.size() >= 10) {
                    const int row = readU16(d, 0);
                    const int col = readU16(d, 2);
                    const QString value = formatExcelNumber(decodeRk(readU32(d, 6)));
                    if (!value.isEmpty())
                        cells[row].insert(col, value);
                }
                break;
            }
            case 0x00BD: { // MULRK
                if (d.size() >= 6) {
                    const int row = readU16(d, 0);
                    const int firstCol = readU16(d, 2);
                    const int lastCol = readU16(d, d.size() - 2);
                    const int count = lastCol - firstCol + 1;
                    for (int i = 0; i < count; ++i) {
                        const qsizetype offset = 4 + qsizetype(i) * 6;
                        if (offset + 6 > d.size() - 2)
                            break;
                        const QString value = formatExcelNumber(decodeRk(readU32(d, offset + 2)));
                        if (!value.isEmpty())
                            cells[row].insert(firstCol + i, value);
                    }
                }
                break;
            }
            case 0x0205: { // BOOLERR
                if (d.size() >= 8) {
                    const int row = readU16(d, 0);
                    const int col = readU16(d, 2);
                    const uchar value = uchar(d.at(6));
                    const uchar isError = uchar(d.at(7));
                    const QString text = isError
                        ? excelErrorText(value)
                        : (value ? QStringLiteral("TRUE") : QStringLiteral("FALSE"));
                    if (!text.isEmpty())
                        cells[row].insert(col, text);
                }
                break;
            }
            case 0x0006: { // FORMULA
                if (d.size() >= 14) {
                    const int row = readU16(d, 0);
                    const int col = readU16(d, 2);
                    pendingStringRow = -1;
                    pendingStringCol = -1;
                    if (uchar(d.at(6)) == 0xFF && uchar(d.at(7)) == 0xFF) {
                        const uchar type = uchar(d.at(12));
                        if (type == 0) {
                            // 字符串结果位于随后的 STRING 记录中。
                            pendingStringRow = row;
                            pendingStringCol = col;
                        } else if (type == 1) {
                            const bool flag = d.size() > 13 && uchar(d.at(13)) != 0;
                            cells[row].insert(col, flag ? QStringLiteral("TRUE")
                                                        : QStringLiteral("FALSE"));
                        } else if (type == 2) {
                            const QString text = d.size() > 13
                                ? excelErrorText(uchar(d.at(13))) : QString();
                            if (!text.isEmpty())
                                cells[row].insert(col, text);
                        }
                    } else {
                        const QString value = formatExcelNumber(readDoubleLE(d, 6));
                        if (!value.isEmpty())
                            cells[row].insert(col, value);
                    }
                }
                break;
            }
            case 0x0207: { // STRING（公式字符串结果）
                const QVector<QByteArray> chunks = gatherContinuation(records, &index);
                BiffStringReader reader(chunks);
                QString value;
                if (readBiffString(reader, version, &value) && !value.isEmpty()
                    && pendingStringRow >= 0) {
                    cells[pendingStringRow].insert(pendingStringCol, value);
                }
                pendingStringRow = -1;
                pendingStringCol = -1;
                break;
            }
            default:
                break;
            }
            ++index;
        }
        sheetCells.append(cells);
    }

    if (sheetCells.isEmpty()) {
        if (error)
            *error = QStringLiteral("No worksheets found in the workbook.");
        return false;
    }
    QString output;
    for (int i = 0; i < sheetCells.size(); ++i) {
        const QString sheetName = sheetNames.value(
            i, QStringLiteral("Sheet%1").arg(i + 1));
        const QStringList rows = buildSheetLines(sheetCells.at(i));
        if (i > 0)
            output.append(QLatin1Char('\n'));
        output.append(QStringLiteral("[Sheet: %1]").arg(sheetName));
        if (!rows.isEmpty()) {
            output.append(QLatin1Char('\n'));
            output.append(rows.join(QLatin1Char('\n')));
        }
        output.append(QLatin1Char('\n'));
    }
    while (output.endsWith(QLatin1Char('\n')))
        output.chop(1);
    if (result)
        *result = output;
    return true;
}

// ---------------------------------------------------------------------------
// PowerPoint（.pptx）：按幻灯片顺序提取文本（段落与表格）
// ---------------------------------------------------------------------------

int slideNumberFromEntry(const QString& name)
{
    const QString prefix = QStringLiteral("ppt/slides/slide");
    const QString suffix = QStringLiteral(".xml");
    if (!name.startsWith(prefix) || !name.endsWith(suffix))
        return -1;
    const QString number = name.mid(prefix.size(),
                                    name.size() - prefix.size() - suffix.size());
    if (number.isEmpty())
        return -1;
    for (const QChar ch : number) {
        if (!ch.isDigit())
            return -1;
    }
    bool ok = false;
    const int value = number.toInt(&ok);
    return ok ? value : -1;
}

QStringList extractSlideLines(const QByteArray& xml)
{
    QStringList lines;
    QString line;
    QString cellText;
    QStringList rowCells;
    bool inText = false;
    bool inTable = false;
    bool inCell = false;

    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement()) {
            const QString name = reader.name().toString();
            if (name == QLatin1String("tbl")) {
                inTable = true;
            } else if (name == QLatin1String("tr")) {
                rowCells.clear();
            } else if (name == QLatin1String("tc")) {
                inCell = true;
                cellText.clear();
            } else if (name == QLatin1String("t")) {
                inText = true;
            } else if (name == QLatin1String("br")) {
                if (inCell)
                    cellText.append(QLatin1Char(' '));
                else if (!line.isEmpty()) {
                    lines.append(line);
                    line.clear();
                }
            }
        } else if (reader.isEndElement()) {
            const QString name = reader.name().toString();
            if (name == QLatin1String("t")) {
                inText = false;
            } else if (name == QLatin1String("p")) {
                if (inCell) {
                    if (!cellText.isEmpty())
                        cellText.append(QLatin1Char(' '));
                } else if (!inTable) {
                    lines.append(line);
                    line.clear();
                }
            } else if (name == QLatin1String("tc")) {
                inCell = false;
                rowCells.append(cellText.trimmed());
            } else if (name == QLatin1String("tr")) {
                if (!rowCells.isEmpty())
                    lines.append(rowCells.join(QLatin1Char('\t')));
                rowCells.clear();
            } else if (name == QLatin1String("tbl")) {
                inTable = false;
            }
        } else if (reader.isCharacters() && inText) {
            if (inCell)
                cellText.append(reader.text());
            else
                line.append(reader.text());
        }
    }
    if (!line.isEmpty())
        lines.append(line);
    while (!lines.isEmpty() && lines.last().trimmed().isEmpty())
        lines.removeLast();
    return lines;
}

bool extractPptxText(const ZipArchive& zip, QString* result, QString* error)
{
    QMap<int, QString> slides;
    const QStringList names = zip.entryNames();
    for (const QString& name : names) {
        const int number = slideNumberFromEntry(name);
        if (number > 0 && !slides.contains(number))
            slides.insert(number, name);
    }
    if (slides.isEmpty()) {
        if (error)
            *error = QStringLiteral("No slides found in the presentation.");
        return false;
    }
    QString output;
    int index = 0;
    for (auto it = slides.constBegin(); it != slides.constEnd(); ++it) {
        QByteArray xml;
        if (!zip.readEntry(it.value(), &xml, error))
            return false;
        const QStringList lines = extractSlideLines(xml);
        if (index > 0)
            output.append(QLatin1Char('\n'));
        output.append(QStringLiteral("[Slide: %1]").arg(it.key()));
        if (!lines.isEmpty()) {
            output.append(QLatin1Char('\n'));
            output.append(lines.join(QLatin1Char('\n')));
        }
        output.append(QLatin1Char('\n'));
        ++index;
    }
    while (output.endsWith(QLatin1Char('\n')))
        output.chop(1);
    if (result)
        *result = output;
    return true;
}

// ---------------------------------------------------------------------------
// PowerPoint 97-2003（.ppt）：OLE2 + PowerPoint 记录流
// ---------------------------------------------------------------------------

constexpr quint16 kPptDocument = 1000;             // 0x03E8
constexpr quint16 kPptSlide = 1006;                // 0x03EE
constexpr quint16 kPptNotes = 1008;                // 0x03F0
constexpr quint16 kPptSlidePersistAtom = 1011;     // 0x03F3
constexpr quint16 kPptMainMaster = 1016;           // 0x03F8
constexpr quint16 kPptTextCharsAtom = 4000;        // 0x0FA0
constexpr quint16 kPptTextBytesAtom = 4008;        // 0x0FA8
constexpr quint16 kPptHandout = 4041;              // 0x0FC9
constexpr quint16 kPptSlideListWithText = 4080;    // 0x0FF0
constexpr quint16 kPptUserEditAtom = 4085;         // 0x0FF5
constexpr quint16 kPptPersistDirectoryAtom = 6002; // 0x1772

struct PptRecordHeader
{
    quint8 version = 0;
    quint16 instance = 0;
    quint16 type = 0;
    quint32 length = 0;
};

bool readPptRecordHeader(const QByteArray& stream, qsizetype offset,
                         PptRecordHeader* header)
{
    if (offset < 0 || offset + 8 > stream.size())
        return false;
    const quint16 verInstance = readU16(stream, offset);
    header->version = quint8(verInstance & 0x000F);
    header->instance = quint16(verInstance >> 4);
    header->type = readU16(stream, offset + 2);
    header->length = readU32(stream, offset + 4);
    return true;
}

void appendPptTextAtom(const QByteArray& stream, const PptRecordHeader& header,
                       qsizetype payloadOffset, QString* out)
{
    if (header.type == kPptTextCharsAtom) {
        const quint32 count = header.length / 2;
        for (quint32 i = 0; i < count; ++i)
            out->append(QChar(readU16(stream, payloadOffset + qsizetype(i) * 2)));
    } else if (header.type == kPptTextBytesAtom) {
        for (quint32 i = 0; i < header.length; ++i)
            out->append(cp1252Char(uchar(stream.at(payloadOffset + qsizetype(i)))));
    }
}

// 递归遍历记录树，收集文本原子；跳过幻灯片列表、备注、母版等非幻灯片正文。
void collectPptText(const QByteArray& stream, qsizetype start, qsizetype end,
                    QString* out, int depth)
{
    if (depth > 32)
        return;
    qsizetype pos = start;
    while (pos + 8 <= end && pos + 8 <= stream.size()) {
        PptRecordHeader header;
        if (!readPptRecordHeader(stream, pos, &header))
            break;
        const qsizetype payload = pos + 8;
        if (qsizetype(header.length) > stream.size() - payload)
            break;
        const qsizetype next = payload + qsizetype(header.length);
        if (next > end)
            break;
        if (header.version == 0x0F) {
            if (header.type != kPptSlideListWithText && header.type != kPptNotes
                && header.type != kPptMainMaster && header.type != kPptHandout) {
                collectPptText(stream, payload, next, out, depth + 1);
            }
        } else if (header.type == kPptTextCharsAtom
                   || header.type == kPptTextBytesAtom) {
            appendPptTextAtom(stream, header, payload, out);
        }
        pos = next;
    }
}

QStringList pptTextToLines(const QString& raw)
{
    QString text;
    text.reserve(raw.size());
    for (const QChar ch : raw) {
        const ushort c = ch.unicode();
        if (c == 0x0D || c == 0x0B) {
            text.append(QLatin1Char('\n'));
        } else if (c == 0x00) {
            continue;
        } else if (c < 0x20 && c != 0x09 && c != 0x0A) {
            continue;
        } else {
            text.append(ch);
        }
    }
    QStringList lines = text.split(QLatin1Char('\n'));
    while (!lines.isEmpty() && lines.last().trimmed().isEmpty())
        lines.removeLast();
    while (!lines.isEmpty() && lines.first().trimmed().isEmpty())
        lines.removeFirst();
    return lines;
}

struct PptPersistDir
{
    QHash<quint32, quint32> offsets; // persistId -> PowerPoint Document 流内偏移
    quint32 documentPersistId = 0;
    bool valid = false;
};

// 通过 CurrentUser 中的当前编辑偏移沿 UserEditAtom 链收集持久目录。
PptPersistDir readPptPersistDirectory(const QByteArray& docStream,
                                      const QByteArray& currentUser)
{
    PptPersistDir result;
    if (currentUser.size() < 12 || docStream.size() < 8)
        return result;
    if (readU32(currentUser, 4) != 0xF3D1C4DFU)
        return result;
    quint32 editOffset = readU32(currentUser, 8);
    int guard = 0;
    bool first = true;
    while (qsizetype(editOffset) + 8 <= docStream.size() && guard++ < 64) {
        PptRecordHeader header;
        if (!readPptRecordHeader(docStream, qsizetype(editOffset), &header)
            || header.type != kPptUserEditAtom) {
            break;
        }
        const qsizetype payload = qsizetype(editOffset) + 8;
        if (payload + 12 > docStream.size())
            break;
        const quint32 offsetLastEdit = readU32(docStream, payload);
        const quint32 offsetPersistDirectory = readU32(docStream, payload + 4);
        const quint32 docPersistIdRef = readU32(docStream, payload + 8);
        if (first) {
            result.documentPersistId = docPersistIdRef;
            first = false;
        }
        if (qsizetype(offsetPersistDirectory) + 8 <= docStream.size()) {
            PptRecordHeader pdHeader;
            if (readPptRecordHeader(docStream, qsizetype(offsetPersistDirectory),
                                    &pdHeader)
                && pdHeader.type == kPptPersistDirectoryAtom) {
                qsizetype pos = qsizetype(offsetPersistDirectory) + 8;
                const qsizetype end = qMin(docStream.size(),
                                           pos + qsizetype(pdHeader.length));
                while (pos + 4 <= end) {
                    const quint32 firstEntry = readU32(docStream, pos);
                    pos += 4;
                    const quint32 persistId = firstEntry & 0x000FFFFFU;
                    const int count = int(firstEntry >> 20);
                    for (int i = 0; i < count && pos + 4 <= end; ++i) {
                        const quint32 offset = readU32(docStream, pos);
                        pos += 4;
                        if (!result.offsets.contains(persistId + quint32(i)))
                            result.offsets.insert(persistId + quint32(i), offset);
                    }
                }
            }
        }
        if (offsetLastEdit == 0 || offsetLastEdit == editOffset)
            break;
        editOffset = offsetLastEdit;
    }
    result.valid = !first && !result.offsets.isEmpty();
    return result;
}

// 读取 Document 容器中幻灯片列表（recInstance == 0）的 SlidePersistAtom 顺序。
QVector<quint32> readPptSlidePersistIds(const QByteArray& docStream,
                                        quint32 documentOffset)
{
    QVector<quint32> ids;
    PptRecordHeader docHeader;
    if (!readPptRecordHeader(docStream, qsizetype(documentOffset), &docHeader)
        || docHeader.type != kPptDocument || docHeader.version != 0x0F) {
        return ids;
    }
    qsizetype pos = qsizetype(documentOffset) + 8;
    const qsizetype end = qMin(docStream.size(), pos + qsizetype(docHeader.length));
    while (pos + 8 <= end) {
        PptRecordHeader child;
        if (!readPptRecordHeader(docStream, pos, &child))
            break;
        const qsizetype payload = pos + 8;
        if (qsizetype(child.length) > docStream.size() - payload)
            break;
        const qsizetype next = payload + qsizetype(child.length);
        if (next > end)
            break;
        if (child.type == kPptSlideListWithText && child.version == 0x0F
            && child.instance == 0) {
            qsizetype inner = payload;
            while (inner + 8 <= next) {
                PptRecordHeader item;
                if (!readPptRecordHeader(docStream, inner, &item))
                    break;
                const qsizetype itemPayload = inner + 8;
                if (qsizetype(item.length) > docStream.size() - itemPayload)
                    break;
                const qsizetype itemNext = itemPayload + qsizetype(item.length);
                if (itemNext > next)
                    break;
                if (item.type == kPptSlidePersistAtom && item.length >= 4)
                    ids.append(readU32(docStream, itemPayload));
                inner = itemNext;
            }
        }
        pos = next;
    }
    return ids;
}

bool extractPptText(const QByteArray& docStream, const QByteArray& currentUser,
                    QString* result, QString* error)
{
    if (docStream.isEmpty()) {
        if (error)
            *error = QStringLiteral("Not a valid PowerPoint document stream.");
        return false;
    }
    QVector<QStringList> slides;

    // 优先依据当前编辑链的持久目录，按幻灯片放映顺序提取各页正文。
    const PptPersistDir persist = readPptPersistDirectory(docStream, currentUser);
    if (persist.valid) {
        const quint32 docOffset = persist.offsets.value(persist.documentPersistId,
                                                        0xFFFFFFFFU);
        if (docOffset != 0xFFFFFFFFU && qsizetype(docOffset) < docStream.size()) {
            const QVector<quint32> slideIds = readPptSlidePersistIds(docStream,
                                                                     docOffset);
            for (quint32 id : slideIds) {
                if (!persist.offsets.contains(id))
                    continue;
                const quint32 offset = persist.offsets.value(id);
                if (qsizetype(offset) + 8 > docStream.size())
                    continue;
                PptRecordHeader header;
                if (!readPptRecordHeader(docStream, qsizetype(offset), &header)
                    || header.type != kPptSlide || header.version != 0x0F) {
                    continue;
                }
                const qsizetype payload = qsizetype(offset) + 8;
                const qsizetype end = qMin(docStream.size(),
                                           payload + qsizetype(header.length));
                QString raw;
                collectPptText(docStream, payload, end, &raw, 0);
                slides.append(pptTextToLines(raw));
            }
        }
    }

    // 兜底：无法解析持久目录时，线性扫描顶层记录中的幻灯片容器。
    if (slides.isEmpty()) {
        qsizetype pos = 0;
        while (pos + 8 <= docStream.size()) {
            PptRecordHeader header;
            if (!readPptRecordHeader(docStream, pos, &header))
                break;
            const qsizetype payload = pos + 8;
            if (qsizetype(header.length) > docStream.size() - payload)
                break;
            if (header.type == kPptSlide && header.version == 0x0F) {
                QString raw;
                collectPptText(docStream, payload,
                               payload + qsizetype(header.length), &raw, 0);
                slides.append(pptTextToLines(raw));
            }
            pos = payload + qsizetype(header.length);
        }
    }

    // 最后兜底：全流扫描（跳过备注、母版、幻灯片列表等非正文文本）。
    if (slides.isEmpty()) {
        QString raw;
        collectPptText(docStream, 0, docStream.size(), &raw, 0);
        const QStringList lines = pptTextToLines(raw);
        if (!lines.isEmpty())
            slides.append(lines);
    }

    if (slides.isEmpty()) {
        if (error)
            *error = QStringLiteral("No slides found in the presentation.");
        return false;
    }
    QString output;
    for (int i = 0; i < slides.size(); ++i) {
        if (i > 0)
            output.append(QLatin1Char('\n'));
        output.append(QStringLiteral("[Slide: %1]").arg(i + 1));
        if (!slides.at(i).isEmpty()) {
            output.append(QLatin1Char('\n'));
            output.append(slides.at(i).join(QLatin1Char('\n')));
        }
        output.append(QLatin1Char('\n'));
    }
    while (output.endsWith(QLatin1Char('\n')))
        output.chop(1);
    if (result)
        *result = output;
    return true;
}

// ---------------------------------------------------------------------------
// PDF 文档（.pdf）：解析对象 / 交叉引用 / 内容流，提取文字内容用于比较
// ---------------------------------------------------------------------------
// 纯 QtCore 实现的最小 PDF 解析器：支持经典 xref 表、xref 流（PDF 1.5+）、
// 对象流（ObjStm）、Flate / ASCIIHex / ASCII85 / RunLength / LZW 过滤，
// 以及 ToUnicode CMap、WinAnsi / MacRoman / Standard 编码与常见 Differences
// 字形名。加密 PDF 不在支持范围内。

bool isPdfWhitespace(uchar c)
{
    return c == 0x00 || c == 0x09 || c == 0x0A || c == 0x0C || c == 0x0D || c == 0x20;
}

bool isPdfDelimiter(uchar c)
{
    return c == '(' || c == ')' || c == '<' || c == '>' || c == '[' || c == ']'
           || c == '{' || c == '}' || c == '/' || c == '%';
}

int pdfHexDigit(uchar c)
{
    if (c >= '0' && c <= '9')
        return int(c - '0');
    if (c >= 'a' && c <= 'f')
        return int(c - 'a' + 10);
    if (c >= 'A' && c <= 'F')
        return int(c - 'A' + 10);
    return -1;
}

QByteArray decodePdfHexDigits(const QByteArray& digits)
{
    QByteArray out;
    out.reserve(digits.size() / 2 + 1);
    int hi = -1;
    for (qsizetype i = 0; i < digits.size(); ++i) {
        const int d = pdfHexDigit(uchar(digits.at(i)));
        if (d < 0)
            continue;
        if (hi < 0) {
            hi = d;
        } else {
            out.append(char((hi << 4) | d));
            hi = -1;
        }
    }
    if (hi >= 0)
        out.append(char(hi << 4));
    return out;
}

QByteArray stripPdfEol(QByteArray bytes)
{
    if (bytes.endsWith("\r\n"))
        bytes.chop(2);
    else if (bytes.endsWith('\n') || bytes.endsWith('\r'))
        bytes.chop(1);
    return bytes;
}

int pdfBytesToInt(const QByteArray& bytes)
{
    int value = 0;
    for (qsizetype i = 0; i < bytes.size() && i < 4; ++i)
        value = (value << 8) | int(uchar(bytes.at(i)));
    return value;
}

QString pdfHexToUnicode(const QByteArray& bytes)
{
    QString out;
    for (qsizetype i = 0; i + 1 < bytes.size(); i += 2) {
        const ushort unit = ushort((int(uchar(bytes.at(i))) << 8) | int(uchar(bytes.at(i + 1))));
        out.append(QChar(unit));
    }
    return out;
}

struct PdfValue
{
    enum Type { Null, Bool, Int, Real, String, Name, Array, Dict, Ref, Keyword, Stream };

    Type type = Null;
    bool boolValue = false;
    qint64 intValue = 0;
    double realValue = 0.0;
    QByteArray bytes;               // String：解码后的字节；Name：名称文本；Stream：原始流数据
    QVector<PdfValue> array;
    QMap<QString, PdfValue> dict;   // Dict 与 Stream 的字典
    int refNum = 0;
    int refGen = 0;

    bool isNull() const { return type == Null; }
    bool isBool() const { return type == Bool; }
    bool isInt() const { return type == Int; }
    bool isNumber() const { return type == Int || type == Real; }
    double toDouble() const { return type == Int ? double(intValue) : realValue; }
    bool isString() const { return type == String; }
    bool isName() const { return type == Name; }
    bool isArray() const { return type == Array; }
    bool isDict() const { return type == Dict || type == Stream; }
    bool isRef() const { return type == Ref; }
    bool isKeyword() const { return type == Keyword; }
    bool isStream() const { return type == Stream; }
    QString name() const { return QString::fromLatin1(bytes); }

    const PdfValue* find(const char* key) const
    {
        if (!isDict())
            return nullptr;
        const auto it = dict.constFind(QLatin1String(key));
        return it == dict.constEnd() ? nullptr : &*it;
    }
};

// PDF 词法 / 语法解析器：解析值、名称、字符串、数组、字典与间接引用。
class PdfLexer
{
public:
    PdfLexer(const QByteArray& data, qsizetype pos = 0)
        : m_data(data)
        , m_pos(pos)
    {
    }

    qsizetype position() const { return m_pos; }
    void setPosition(qsizetype pos) { m_pos = pos; }

    void skipWhitespace()
    {
        const qsizetype n = m_data.size();
        qsizetype p = m_pos;
        while (p < n) {
            const uchar c = uchar(m_data.at(p));
            if (isPdfWhitespace(c)) {
                ++p;
            } else if (c == '%') {
                while (p < n && m_data.at(p) != '\r' && m_data.at(p) != '\n')
                    ++p;
            } else {
                break;
            }
        }
        m_pos = p;
    }

    QString parseKeyword()
    {
        const qsizetype n = m_data.size();
        qsizetype p = m_pos;
        while (p < n) {
            const uchar c = uchar(m_data.at(p));
            if (isPdfWhitespace(c) || isPdfDelimiter(c))
                break;
            ++p;
        }
        const QString word = QString::fromLatin1(m_data.mid(m_pos, p - m_pos));
        m_pos = p;
        return word;
    }

    bool parseValue(PdfValue* out, int depth = 0)
    {
        if (!out || depth > 64)
            return false;
        skipWhitespace();
        const qsizetype n = m_data.size();
        if (m_pos >= n)
            return false;
        const uchar c = uchar(m_data.at(m_pos));
        if (c == '/')
            return parseName(out);
        if (c == '(') {
            QByteArray bytes;
            if (!parseLiteralString(&bytes))
                return false;
            out->type = PdfValue::String;
            out->bytes = bytes;
            return true;
        }
        if (c == '<') {
            if (m_pos + 1 < n && m_data.at(m_pos + 1) == '<') {
                m_pos += 2;
                out->type = PdfValue::Dict;
                out->dict.clear();
                for (;;) {
                    skipWhitespace();
                    if (m_pos + 1 >= n)
                        return false;
                    if (m_data.at(m_pos) == '>' && m_data.at(m_pos + 1) == '>') {
                        m_pos += 2;
                        break;
                    }
                    if (m_data.at(m_pos) != '/')
                        return false;
                    PdfValue key;
                    if (!parseName(&key))
                        return false;
                    PdfValue value;
                    if (!parseValue(&value, depth + 1))
                        return false;
                    out->dict.insert(QString::fromLatin1(key.bytes), value);
                }
                return true;
            }
            QByteArray bytes;
            if (!parseHexString(&bytes))
                return false;
            out->type = PdfValue::String;
            out->bytes = bytes;
            return true;
        }
        if (c == '[') {
            ++m_pos;
            out->type = PdfValue::Array;
            out->array.clear();
            for (;;) {
                skipWhitespace();
                if (m_pos >= n)
                    return false;
                if (m_data.at(m_pos) == ']') {
                    ++m_pos;
                    break;
                }
                PdfValue item;
                if (!parseValue(&item, depth + 1))
                    return false;
                out->array.append(item);
            }
            return true;
        }
        if (c == '+' || c == '-' || c == '.' || (c >= '0' && c <= '9')) {
            double number = 0.0;
            bool isInt = false;
            qint64 intValue = 0;
            if (!parseNumberToken(&number, &isInt, &intValue))
                return false;
            if (isInt) {
                const qsizetype save = m_pos;
                skipWhitespace();
                if (m_pos < n && m_data.at(m_pos) >= '0' && m_data.at(m_pos) <= '9') {
                    double genNumber = 0.0;
                    bool genIsInt = false;
                    qint64 genValue = 0;
                    if (parseNumberToken(&genNumber, &genIsInt, &genValue) && genIsInt) {
                        skipWhitespace();
                        if (m_pos < n && m_data.at(m_pos) == 'R'
                            && (m_pos + 1 >= n
                                || isPdfWhitespace(uchar(m_data.at(m_pos + 1)))
                                || isPdfDelimiter(uchar(m_data.at(m_pos + 1))))) {
                            ++m_pos;
                            out->type = PdfValue::Ref;
                            out->refNum = int(intValue);
                            out->refGen = int(genValue);
                            return true;
                        }
                    }
                }
                m_pos = save;
                out->type = PdfValue::Int;
                out->intValue = intValue;
                return true;
            }
            out->type = PdfValue::Real;
            out->realValue = number;
            return true;
        }
        if (c == ')' || c == '>' || c == ']' || c == '}' || c == '{')
            return false;
        const QString word = parseKeyword();
        if (word.isEmpty())
            return false;
        if (word == QLatin1String("true")) {
            out->type = PdfValue::Bool;
            out->boolValue = true;
            return true;
        }
        if (word == QLatin1String("false")) {
            out->type = PdfValue::Bool;
            out->boolValue = false;
            return true;
        }
        if (word == QLatin1String("null")) {
            out->type = PdfValue::Null;
            return true;
        }
        out->type = PdfValue::Keyword;
        out->bytes = word.toLatin1();
        return true;
    }

private:
    bool parseName(PdfValue* out)
    {
        const qsizetype n = m_data.size();
        qsizetype p = m_pos + 1;
        QByteArray bytes;
        while (p < n) {
            const uchar c = uchar(m_data.at(p));
            if (isPdfWhitespace(c) || isPdfDelimiter(c))
                break;
            if (c == '#' && p + 2 < n) {
                const int hi = pdfHexDigit(uchar(m_data.at(p + 1)));
                const int lo = pdfHexDigit(uchar(m_data.at(p + 2)));
                if (hi >= 0 && lo >= 0) {
                    bytes.append(char((hi << 4) | lo));
                    p += 3;
                    continue;
                }
            }
            bytes.append(char(c));
            ++p;
        }
        m_pos = p;
        out->type = PdfValue::Name;
        out->bytes = bytes;
        return true;
    }

    bool parseLiteralString(QByteArray* out)
    {
        const qsizetype n = m_data.size();
        qsizetype p = m_pos + 1;
        int depth = 1;
        QByteArray bytes;
        while (p < n) {
            const uchar c = uchar(m_data.at(p));
            if (c == '\\') {
                ++p;
                if (p >= n)
                    break;
                const uchar e = uchar(m_data.at(p));
                if (e == 'n') {
                    bytes.append('\n');
                    ++p;
                } else if (e == 'r') {
                    bytes.append('\r');
                    ++p;
                } else if (e == 't') {
                    bytes.append('\t');
                    ++p;
                } else if (e == 'b') {
                    bytes.append('\b');
                    ++p;
                } else if (e == 'f') {
                    bytes.append('\f');
                    ++p;
                } else if (e == '(' || e == ')' || e == '\\') {
                    bytes.append(char(e));
                    ++p;
                } else if (e == '\r') {
                    ++p;
                    if (p < n && m_data.at(p) == '\n')
                        ++p;
                } else if (e == '\n') {
                    ++p;
                } else if (e >= '0' && e <= '7') {
                    int val = 0;
                    int count = 0;
                    while (p < n && count < 3 && m_data.at(p) >= '0' && m_data.at(p) <= '7') {
                        val = val * 8 + int(m_data.at(p) - '0');
                        ++p;
                        ++count;
                    }
                    bytes.append(char(val & 0xFF));
                } else {
                    bytes.append(char(e));
                    ++p;
                }
            } else if (c == '(') {
                ++depth;
                bytes.append(char(c));
                ++p;
            } else if (c == ')') {
                --depth;
                ++p;
                if (depth == 0)
                    break;
                bytes.append(char(c));
            } else if (c == '\r') {
                bytes.append('\n');
                ++p;
                if (p < n && m_data.at(p) == '\n')
                    ++p;
            } else {
                bytes.append(char(c));
                ++p;
            }
        }
        m_pos = p;
        *out = bytes;
        return true;
    }

    bool parseHexString(QByteArray* out)
    {
        const qsizetype n = m_data.size();
        qsizetype p = m_pos + 1;
        QByteArray digits;
        while (p < n && m_data.at(p) != '>') {
            const uchar c = uchar(m_data.at(p));
            if (!isPdfWhitespace(c))
                digits.append(char(c));
            ++p;
        }
        if (p < n)
            ++p;
        m_pos = p;
        *out = decodePdfHexDigits(digits);
        return true;
    }

    bool parseNumberToken(double* value, bool* isInt, qint64* intValue)
    {
        const qsizetype n = m_data.size();
        const qsizetype start = m_pos;
        qsizetype p = m_pos;
        if (p < n && (m_data.at(p) == '+' || m_data.at(p) == '-'))
            ++p;
        bool seenDot = false;
        bool seenDigit = false;
        while (p < n) {
            const char ch = m_data.at(p);
            if (ch >= '0' && ch <= '9') {
                seenDigit = true;
                ++p;
            } else if (ch == '.' && !seenDot) {
                seenDot = true;
                ++p;
            } else {
                break;
            }
        }
        if (!seenDigit) {
            m_pos = (p > start) ? p : start + 1;
            if (value)
                *value = 0.0;
            if (isInt)
                *isInt = !seenDot;
            if (intValue)
                *intValue = 0;
            return true;
        }
        const QByteArray token = m_data.mid(start, p - start);
        m_pos = p;
        bool ok = false;
        if (seenDot) {
            const double d = token.toDouble(&ok);
            if (value)
                *value = ok ? d : 0.0;
            if (isInt)
                *isInt = false;
            if (intValue)
                *intValue = 0;
        } else {
            const qint64 v = token.toLongLong(&ok);
            if (value)
                *value = ok ? double(v) : 0.0;
            if (isInt)
                *isInt = true;
            if (intValue)
                *intValue = ok ? v : 0;
        }
        return true;
    }

    const QByteArray& m_data;
    qsizetype m_pos = 0;
};

// PDF 流过滤解码
bool inflatePdfZlib(const QByteArray& input, QByteArray* out, QString* error)
{
    if (input.size() >= 2) {
        const uchar cmf = uchar(input.at(0));
        const uchar flg = uchar(input.at(1));
        if ((cmf & 0x0F) == 8 && (((int(cmf) << 8) | int(flg)) % 31) == 0) {
            qsizetype header = 2;
            if (flg & 0x20)
                header += 4;
            if (input.size() > header) {
                QByteArray inflated;
                QString inflateError;
                if (inflateRaw(input.mid(header), -1, &inflated, &inflateError)) {
                    *out = inflated;
                    return true;
                }
            }
        }
    }
    // 少数 PDF 写入的是不带 zlib 头的原始 deflate 流。
    QByteArray inflated;
    QString inflateError;
    if (inflateRaw(input, -1, &inflated, &inflateError)) {
        *out = inflated;
        return true;
    }
    if (error)
        *error = QStringLiteral("Failed to decompress PDF stream.");
    return false;
}

bool pdfAsciiHexDecode(const QByteArray& input, QByteArray* out)
{
    QByteArray digits;
    for (qsizetype i = 0; i < input.size(); ++i) {
        const uchar c = uchar(input.at(i));
        if (c == '>')
            break;
        if (!isPdfWhitespace(c))
            digits.append(char(c));
    }
    *out = decodePdfHexDigits(digits);
    return true;
}

bool pdfAscii85Decode(const QByteArray& input, QByteArray* out)
{
    QByteArray result;
    int group[5] = {0, 0, 0, 0, 0};
    int count = 0;
    for (qsizetype i = 0; i < input.size(); ++i) {
        const uchar c = uchar(input.at(i));
        if (isPdfWhitespace(c))
            continue;
        if (c == '~')
            break;
        if (c == 'z' && count == 0) {
            result.append(QByteArray(4, '\0'));
            continue;
        }
        if (c >= '!' && c <= 'u') {
            group[count++] = int(c - '!');
            if (count == 5) {
                quint64 v = 0;
                for (int k = 0; k < 5; ++k)
                    v = v * 85 + quint64(group[k]);
                for (int k = 3; k >= 0; --k)
                    result.append(char((v >> (8 * k)) & 0xFF));
                count = 0;
            }
        }
    }
    if (count > 0) {
        const int original = count;
        while (count < 5)
            group[count++] = 84;
        quint64 v = 0;
        for (int k = 0; k < 5; ++k)
            v = v * 85 + quint64(group[k]);
        for (int k = 0; k < original - 1; ++k)
            result.append(char((v >> (8 * (3 - k))) & 0xFF));
    }
    *out = result;
    return true;
}

bool pdfRunLengthDecode(const QByteArray& input, QByteArray* out)
{
    QByteArray result;
    qsizetype i = 0;
    const qsizetype n = input.size();
    while (i < n) {
        const uchar length = uchar(input.at(i++));
        if (length == 128)
            break;
        if (length < 128) {
            const qsizetype count = qMin<qsizetype>(qsizetype(length) + 1, n - i);
            result.append(input.constData() + i, count);
            i += count;
        } else {
            if (i < n)
                result.append(QByteArray(257 - int(length), input.at(i)));
            ++i;
        }
    }
    *out = result;
    return true;
}

bool pdfLzwDecode(const QByteArray& input, int earlyChange, QByteArray* out)
{
    QVector<QByteArray> table;
    table.reserve(4096);
    for (int i = 0; i < 256; ++i)
        table.append(QByteArray(1, char(i)));
    table.append(QByteArray()); // 256：清表
    table.append(QByteArray()); // 257：结束
    int codeLen = 9;
    qsizetype bitPos = 0;
    const qsizetype totalBits = input.size() * 8;
    QByteArray prev;
    bool hasPrev = false;
    out->clear();
    for (;;) {
        if (bitPos + codeLen > totalBits)
            break;
        int code = 0;
        for (int i = 0; i < codeLen; ++i) {
            const uchar byte = uchar(input.at(bitPos >> 3));
            const int bit = (int(byte) >> (7 - int(bitPos & 7))) & 1;
            code = (code << 1) | bit;
            ++bitPos;
        }
        if (code == 257)
            break;
        if (code == 256) {
            table.resize(258);
            codeLen = 9;
            prev.clear();
            hasPrev = false;
            continue;
        }
        QByteArray entry;
        if (code < table.size()) {
            entry = table.at(code);
        } else if (code == table.size() && hasPrev && !prev.isEmpty()) {
            entry = prev;
            entry.append(prev.at(0));
        } else {
            break;
        }
        if (entry.isEmpty()) {
            prev = entry;
            hasPrev = false;
            continue;
        }
        out->append(entry);
        if (hasPrev) {
            if (table.size() < 4096) {
                QByteArray added = prev;
                added.append(entry.at(0));
                table.append(added);
            }
            const int next = table.size() + earlyChange;
            if (next >= 2048)
                codeLen = 12;
            else if (next >= 1024)
                codeLen = 11;
            else if (next >= 512)
                codeLen = 10;
            else
                codeLen = 9;
        }
        prev = entry;
        hasPrev = true;
        if (out->size() > 512 * 1024 * 1024)
            return false;
    }
    return true;
}

// PDF 文档：交叉引用、对象解析、流解码
class PdfDocument
{
public:
    bool loadFromData(const QByteArray& data, QString* error)
    {
        m_data = data;
        m_xref.clear();
        m_cache.clear();
        m_objStmCache.clear();
        m_trailer.clear();
        m_visitedXref.clear();
        m_root = PdfValue();

        if (m_data.left(1024).indexOf(QByteArrayLiteral("%PDF-")) < 0) {
            if (error)
                *error = QStringLiteral("Not a valid PDF file.");
            return false;
        }
        const qsizetype startIdx = m_data.lastIndexOf(QByteArrayLiteral("startxref"));
        if (startIdx >= 0) {
            PdfLexer lexer(m_data, startIdx + 9);
            PdfValue offsetValue;
            if (lexer.parseValue(&offsetValue) && offsetValue.isInt())
                loadXref(offsetValue.intValue);
        }
        if (m_xref.isEmpty() || !m_trailer.contains(QStringLiteral("Root")))
            rebuildByScan();
        if (m_trailer.contains(QStringLiteral("Encrypt"))) {
            if (error)
                *error = QStringLiteral("Encrypted PDF files are not supported.");
            return false;
        }
        m_root = resolve(m_trailer.value(QStringLiteral("Root")));
        if (!m_root.isDict()) {
            if (error)
                *error = QStringLiteral("Invalid PDF file (missing catalog).");
            return false;
        }
        return true;
    }

    const PdfValue& root() const { return m_root; }

    PdfValue resolve(const PdfValue& value, int depth = 0)
    {
        PdfValue current = value;
        int guard = 0;
        while (current.isRef() && guard < 32 && depth < 32) {
            current = object(current.refNum, depth + 1);
            ++guard;
        }
        return current;
    }

    PdfValue object(int num, int depth = 0)
    {
        if (m_cache.contains(num))
            return m_cache.value(num);
        if (depth > 32 || !m_xref.contains(num))
            return PdfValue();
        const PdfXrefEntry entry = m_xref.value(num);
        if (entry.kind == PdfXrefEntry::InUse) {
            m_cache.insert(num, PdfValue()); // 防止循环引用
            PdfValue value;
            int objNum = 0;
            int objGen = 0;
            if (parseIndirectAt(entry.offset, &objNum, &objGen, &value))
                m_cache.insert(num, value);
            return m_cache.value(num);
        }
        if (entry.kind == PdfXrefEntry::Compressed) {
            const QHash<int, PdfValue> objects = loadObjectStream(entry.objStm, depth + 1);
            const PdfValue value = objects.value(num);
            m_cache.insert(num, value);
            return value;
        }
        return PdfValue();
    }

    bool decodeStream(const PdfValue& stream, QByteArray* out, QString* error)
    {
        if (!out)
            return false;
        *out = QByteArray();
        if (!stream.isStream()) {
            if (error)
                *error = QStringLiteral("Not a PDF stream.");
            return false;
        }
        QByteArray data = stream.bytes;
        const PdfValue filtersValue = resolve(stream.dict.value(QStringLiteral("Filter")));
        const PdfValue parmsValue = resolve(stream.dict.value(QStringLiteral("DecodeParms")));
        QVector<PdfValue> filters;
        if (filtersValue.isArray()) {
            for (const PdfValue& item : filtersValue.array)
                filters.append(resolve(item));
        } else if (!filtersValue.isNull()) {
            filters.append(filtersValue);
        }
        if (filters.isEmpty()) {
            *out = data;
            return true;
        }
        QVector<PdfValue> parms;
        if (parmsValue.isArray()) {
            for (const PdfValue& item : parmsValue.array)
                parms.append(resolve(item));
        } else if (!parmsValue.isNull()) {
            for (int i = 0; i < filters.size(); ++i)
                parms.append(parmsValue);
        }
        for (int i = 0; i < filters.size(); ++i) {
            const PdfValue& filter = filters.at(i);
            const PdfValue parm = (i < parms.size() && parms.at(i).isDict()) ? parms.at(i)
                                                                             : PdfValue();
            if (!filter.isName()) {
                if (error)
                    *error = QStringLiteral("Unsupported PDF stream filter.");
                return false;
            }
            const QString name = filter.name();
            if (name == QLatin1String("FlateDecode") || name == QLatin1String("Fl")) {
                QByteArray inflated;
                QString inflateError;
                if (!inflatePdfZlib(data, &inflated, &inflateError)) {
                    if (error)
                        *error = inflateError;
                    return false;
                }
                QByteArray predicted;
                if (!applyPredictor(inflated, parm, &predicted)) {
                    if (error)
                        *error = QStringLiteral("Corrupt PDF predictor data.");
                    return false;
                }
                data = predicted;
            } else if (name == QLatin1String("ASCIIHexDecode") || name == QLatin1String("AHx")) {
                QByteArray decoded;
                pdfAsciiHexDecode(data, &decoded);
                data = decoded;
            } else if (name == QLatin1String("ASCII85Decode") || name == QLatin1String("A85")) {
                QByteArray decoded;
                pdfAscii85Decode(data, &decoded);
                data = decoded;
            } else if (name == QLatin1String("RunLengthDecode") || name == QLatin1String("RL")) {
                QByteArray decoded;
                pdfRunLengthDecode(data, &decoded);
                data = decoded;
            } else if (name == QLatin1String("LZWDecode") || name == QLatin1String("LZW")) {
                int earlyChange = 1;
                if (parm.isDict()) {
                    const PdfValue ec = resolve(parm.dict.value(QStringLiteral("EarlyChange")));
                    if (ec.isInt())
                        earlyChange = int(ec.intValue);
                }
                QByteArray decoded;
                if (!pdfLzwDecode(data, earlyChange, &decoded)) {
                    if (error)
                        *error = QStringLiteral("Corrupt LZW stream.");
                    return false;
                }
                QByteArray predicted;
                if (!applyPredictor(decoded, parm, &predicted)) {
                    if (error)
                        *error = QStringLiteral("Corrupt PDF predictor data.");
                    return false;
                }
                data = predicted;
            } else {
                if (error)
                    *error = QStringLiteral("Unsupported PDF stream filter: %1").arg(name);
                return false;
            }
        }
        *out = data;
        return true;
    }

private:
    struct PdfXrefEntry
    {
        enum Kind { Free, InUse, Compressed };
        Kind kind = Free;
        qsizetype offset = 0;
        int gen = 0;
        int objStm = 0;
        int index = 0;
    };

    bool applyPredictor(const QByteArray& input, const PdfValue& parm, QByteArray* out)
    {
        *out = input;
        if (!parm.isDict())
            return true;
        const PdfValue predValue = resolve(parm.dict.value(QStringLiteral("Predictor")));
        if (!predValue.isInt() || predValue.intValue <= 1)
            return true;
        const int predictor = int(predValue.intValue);
        int colors = 1;
        int bpc = 8;
        int columns = 1;
        const PdfValue colorsValue = resolve(parm.dict.value(QStringLiteral("Colors")));
        if (colorsValue.isInt() && colorsValue.intValue > 0)
            colors = int(colorsValue.intValue);
        const PdfValue bpcValue = resolve(parm.dict.value(QStringLiteral("BitsPerComponent")));
        if (bpcValue.isInt() && bpcValue.intValue > 0)
            bpc = int(bpcValue.intValue);
        const PdfValue columnsValue = resolve(parm.dict.value(QStringLiteral("Columns")));
        if (columnsValue.isInt() && columnsValue.intValue > 0)
            columns = int(columnsValue.intValue);
        const qint64 rowBytes64 = (qint64(colors) * columns * bpc + 7) / 8;
        if (rowBytes64 <= 0 || rowBytes64 > 100 * 1024 * 1024)
            return true;
        const int rowBytes = int(rowBytes64);
        const int bpp = qMax(1, (colors * bpc) / 8);
        if (predictor == 2) {
            if (bpc != 8)
                return true;
            QByteArray data = input;
            for (qsizetype row = 0; row < data.size(); row += rowBytes) {
                const qsizetype end = qMin(row + rowBytes, data.size());
                for (qsizetype i = row + bpp; i < end; ++i)
                    data[i] = char((int(uchar(data.at(i))) + int(uchar(data.at(i - bpp)))) & 0xFF);
            }
            *out = data;
            return true;
        }
        if (predictor >= 10) {
            QByteArray result;
            result.reserve(input.size());
            QByteArray prev(rowBytes, '\0');
            QByteArray row(rowBytes, '\0');
            qsizetype pos = 0;
            const qsizetype n = input.size();
            while (pos < n) {
                const int filterType = int(uchar(input.at(pos++)));
                const qsizetype avail = qMin<qsizetype>(rowBytes, n - pos);
                if (avail > 0)
                    std::memcpy(row.data(), input.constData() + pos, size_t(avail));
                if (avail < rowBytes)
                    std::memset(row.data() + avail, 0, size_t(rowBytes - avail));
                pos = qMin(n, pos + rowBytes);
                if (filterType == 1) {
                    for (int i = bpp; i < rowBytes; ++i)
                        row[i] = char((int(uchar(row.at(i))) + int(uchar(row.at(i - bpp)))) & 0xFF);
                } else if (filterType == 2) {
                    for (int i = 0; i < rowBytes; ++i)
                        row[i] = char((int(uchar(row.at(i))) + int(uchar(prev.at(i)))) & 0xFF);
                } else if (filterType == 3) {
                    for (int i = 0; i < rowBytes; ++i) {
                        const int left = i >= bpp ? int(uchar(row.at(i - bpp))) : 0;
                        row[i] = char((int(uchar(row.at(i))) + ((left + int(uchar(prev.at(i)))) >> 1)) & 0xFF);
                    }
                } else if (filterType == 4) {
                    for (int i = 0; i < rowBytes; ++i) {
                        const int a = i >= bpp ? int(uchar(row.at(i - bpp))) : 0;
                        const int b = int(uchar(prev.at(i)));
                        const int c = i >= bpp ? int(uchar(prev.at(i - bpp))) : 0;
                        const int p = a + b - c;
                        const int pa = qAbs(p - a);
                        const int pb = qAbs(p - b);
                        const int pc = qAbs(p - c);
                        int pr = c;
                        if (pa <= pb && pa <= pc)
                            pr = a;
                        else if (pb <= pc)
                            pr = b;
                        row[i] = char((int(uchar(row.at(i))) + pr) & 0xFF);
                    }
                }
                result.append(row);
                prev = row;
            }
            *out = result;
            return true;
        }
        return true;
    }

    void mergeTrailer(const QMap<QString, PdfValue>& dict)
    {
        static const char* const kKeys[] = {"Root", "Info", "Encrypt", "ID", "Size"};
        for (const char* key : kKeys) {
            const QString k = QLatin1String(key);
            const auto it = dict.constFind(k);
            if (it != dict.constEnd() && !m_trailer.contains(k))
                m_trailer.insert(k, *it);
        }
    }

    bool parseIndirectAt(qsizetype offset, int* num, int* gen, PdfValue* out)
    {
        if (!out || offset < 0 || offset >= m_data.size())
            return false;
        PdfLexer lexer(m_data, offset);
        PdfValue numValue;
        PdfValue genValue;
        if (!lexer.parseValue(&numValue) || !numValue.isInt())
            return false;
        if (!lexer.parseValue(&genValue) || !genValue.isInt())
            return false;
        lexer.skipWhitespace();
        if (lexer.parseKeyword() != QLatin1String("obj"))
            return false;
        if (num)
            *num = int(numValue.intValue);
        if (gen)
            *gen = int(genValue.intValue);
        PdfValue value;
        if (!lexer.parseValue(&value))
            return false;
        if (value.isDict()) {
            const qsizetype save = lexer.position();
            lexer.skipWhitespace();
            const QString maybeStream = lexer.parseKeyword();
            if (maybeStream == QLatin1String("stream")) {
                qsizetype pos = lexer.position();
                if (pos + 1 < m_data.size() && m_data.at(pos) == '\r'
                    && m_data.at(pos + 1) == '\n')
                    pos += 2;
                else if (pos < m_data.size()
                         && (m_data.at(pos) == '\n' || m_data.at(pos) == '\r'))
                    pos += 1;
                qint64 length = -1;
                const PdfValue* lengthValue = value.find("Length");
                if (lengthValue) {
                    const PdfValue resolvedLength = lengthValue->isRef()
                                                        ? object(lengthValue->refNum)
                                                        : *lengthValue;
                    if (resolvedLength.isInt() && resolvedLength.intValue >= 0)
                        length = resolvedLength.intValue;
                }
                QByteArray raw;
                bool found = false;
                if (length >= 0 && pos + qsizetype(length) <= m_data.size()) {
                    const qsizetype tailStart = pos + qsizetype(length);
                    qsizetype tail = tailStart;
                    while (tail < m_data.size() && isPdfWhitespace(uchar(m_data.at(tail))))
                        ++tail;
                    if (m_data.mid(tail, 9) == QByteArrayLiteral("endstream")) {
                        raw = m_data.mid(pos, qsizetype(length));
                        found = true;
                    }
                }
                if (!found) {
                    const qsizetype endIdx = m_data.indexOf(QByteArrayLiteral("endstream"), pos);
                    if (endIdx < 0)
                        raw = m_data.mid(pos);
                    else
                        raw = stripPdfEol(m_data.mid(pos, endIdx - pos));
                }
                value.type = PdfValue::Stream;
                value.bytes = raw;
            } else {
                lexer.setPosition(save);
            }
        }
        *out = value;
        return true;
    }

    void loadXref(qsizetype offset, int depth = 0)
    {
        if (depth > 32 || offset < 0 || offset >= m_data.size()
            || m_visitedXref.contains(offset))
            return;
        m_visitedXref.insert(offset);
        PdfLexer lexer(m_data, offset);
        lexer.skipWhitespace();
        if (m_data.mid(lexer.position(), 4) == QByteArrayLiteral("xref")) {
            lexer.setPosition(lexer.position() + 4);
            for (;;) {
                lexer.skipWhitespace();
                if (lexer.position() >= m_data.size())
                    return;
                if (m_data.mid(lexer.position(), 7) == QByteArrayLiteral("trailer")) {
                    lexer.setPosition(lexer.position() + 7);
                    PdfValue trailer;
                    if (lexer.parseValue(&trailer) && trailer.isDict()) {
                        mergeTrailer(trailer.dict);
                        const PdfValue* prev = trailer.find("Prev");
                        if (prev && prev->isInt())
                            loadXref(qsizetype(prev->intValue), depth + 1);
                        const PdfValue* xrefStm = trailer.find("XRefStm");
                        if (xrefStm && xrefStm->isInt())
                            loadXref(qsizetype(xrefStm->intValue), depth + 1);
                    }
                    return;
                }
                PdfValue startValue;
                PdfValue countValue;
                if (!lexer.parseValue(&startValue) || !lexer.parseValue(&countValue))
                    return;
                if (!startValue.isInt() || !countValue.isInt() || countValue.intValue < 0
                    || countValue.intValue > 10000000)
                    return;
                for (qint64 i = 0; i < countValue.intValue; ++i) {
                    lexer.skipWhitespace();
                    PdfValue offValue;
                    PdfValue genValue;
                    if (!lexer.parseValue(&offValue) || !lexer.parseValue(&genValue))
                        return;
                    lexer.skipWhitespace();
                    if (lexer.position() >= m_data.size())
                        return;
                    const char type = m_data.at(lexer.position());
                    lexer.setPosition(lexer.position() + 1);
                    if (type == 'n' && offValue.isInt()) {
                        const int objNum = int(startValue.intValue + i);
                        if (!m_xref.contains(objNum)) {
                            PdfXrefEntry entry;
                            entry.kind = PdfXrefEntry::InUse;
                            entry.offset = qsizetype(offValue.intValue);
                            entry.gen = genValue.isInt() ? int(genValue.intValue) : 0;
                            m_xref.insert(objNum, entry);
                        }
                    }
                }
            }
        }
        // xref 流（PDF 1.5+）
        int objNum = 0;
        int objGen = 0;
        PdfValue obj;
        if (!parseIndirectAt(offset, &objNum, &objGen, &obj) || !obj.isStream())
            return;
        const QMap<QString, PdfValue> dict = obj.dict;
        mergeTrailer(dict);
        const auto prevIt = dict.constFind(QStringLiteral("Prev"));
        if (prevIt != dict.constEnd() && prevIt->isInt())
            loadXref(qsizetype(prevIt->intValue), depth + 1);
        const auto typeIt = dict.constFind(QStringLiteral("Type"));
        if (typeIt == dict.constEnd()
            || resolve(*typeIt).name() != QLatin1String("XRef"))
            return;
        const PdfValue wValue = resolve(dict.value(QStringLiteral("W")));
        if (!wValue.isArray() || wValue.array.size() < 3)
            return;
        int widths[3] = {0, 0, 0};
        for (int i = 0; i < 3; ++i) {
            const PdfValue width = resolve(wValue.array.at(i));
            if (!width.isInt() || width.intValue < 0 || width.intValue > 8)
                return;
            widths[i] = int(width.intValue);
        }
        const PdfValue sizeValue = resolve(dict.value(QStringLiteral("Size")));
        const PdfValue indexValue = resolve(dict.value(QStringLiteral("Index")));
        QVector<qint64> index;
        if (indexValue.isArray() && indexValue.array.size() >= 2) {
            for (const PdfValue& item : indexValue.array) {
                const PdfValue resolved = resolve(item);
                index.append(resolved.isInt() ? resolved.intValue : 0);
            }
        } else {
            index.append(0);
            index.append(sizeValue.isInt() ? sizeValue.intValue : 0);
        }
        QByteArray content;
        QString decodeError;
        if (!decodeStream(obj, &content, &decodeError))
            return;
        const qsizetype entrySize = widths[0] + widths[1] + widths[2];
        if (entrySize <= 0)
            return;
        qsizetype pos = 0;
        for (int k = 0; k + 1 < index.size(); k += 2) {
            const qint64 start = index.at(k);
            const qint64 count = index.at(k + 1);
            for (qint64 i = 0; i < count; ++i) {
                if (pos + entrySize > content.size())
                    return;
                qint64 vals[3] = {0, 0, 0};
                for (int f = 0; f < 3; ++f) {
                    if (widths[f] == 0)
                        continue;
                    qint64 v = 0;
                    for (int b = 0; b < widths[f]; ++b)
                        v = (v << 8) | qint64(uchar(content.at(pos++)));
                    vals[f] = v;
                }
                const qint64 type = widths[0] > 0 ? vals[0] : 1;
                const int target = int(start + i);
                if (type == 1) {
                    if (!m_xref.contains(target)) {
                        PdfXrefEntry entry;
                        entry.kind = PdfXrefEntry::InUse;
                        entry.offset = qsizetype(vals[1]);
                        entry.gen = int(vals[2]);
                        m_xref.insert(target, entry);
                    }
                } else if (type == 2) {
                    if (!m_xref.contains(target)) {
                        PdfXrefEntry entry;
                        entry.kind = PdfXrefEntry::Compressed;
                        entry.objStm = int(vals[1]);
                        entry.index = int(vals[2]);
                        m_xref.insert(target, entry);
                    }
                }
            }
        }
    }

    bool containsEncryptReference() const
    {
        qsizetype pos = 0;
        const qsizetype n = m_data.size();
        while (pos < n) {
            const qsizetype idx = m_data.indexOf(QByteArrayLiteral("/Encrypt"), pos);
            if (idx < 0)
                return false;
            qsizetype p = idx + 8;
            bool ok = true;
            for (int field = 0; field < 2 && ok; ++field) {
                qsizetype ws = p;
                while (ws < n && isPdfWhitespace(uchar(m_data.at(ws))))
                    ++ws;
                if (ws == p) {
                    ok = false;
                    break;
                }
                p = ws;
                qsizetype digits = p;
                while (digits < n && m_data.at(digits) >= '0' && m_data.at(digits) <= '9')
                    ++digits;
                if (digits == p) {
                    ok = false;
                    break;
                }
                p = digits;
            }
            if (ok) {
                qsizetype ws = p;
                while (ws < n && isPdfWhitespace(uchar(m_data.at(ws))))
                    ++ws;
                if (ws > p && ws < n && m_data.at(ws) == 'R')
                    return true;
            }
            pos = idx + 8;
        }
        return false;
    }

    void rebuildByScan()
    {
        m_xref.clear();
        m_cache.clear();
        m_objStmCache.clear();
        const qsizetype n = m_data.size();
        qsizetype pos = 0;
        while (pos < n) {
            const qsizetype idx = m_data.indexOf(QByteArrayLiteral("obj"), pos);
            if (idx < 0)
                break;
            pos = idx + 3;
            if (idx == 0 || !isPdfWhitespace(uchar(m_data.at(idx - 1))))
                continue;
            if (idx + 3 < n && !isPdfWhitespace(uchar(m_data.at(idx + 3)))
                && !isPdfDelimiter(uchar(m_data.at(idx + 3))))
                continue;
            qsizetype q = idx - 1;
            while (q >= 0 && isPdfWhitespace(uchar(m_data.at(q))))
                --q;
            const qsizetype genEnd = q + 1;
            while (q >= 0 && m_data.at(q) >= '0' && m_data.at(q) <= '9')
                --q;
            const qsizetype genStart = q + 1;
            if (genStart == genEnd || q < 0 || !isPdfWhitespace(uchar(m_data.at(q))))
                continue;
            while (q >= 0 && isPdfWhitespace(uchar(m_data.at(q))))
                --q;
            const qsizetype numEnd = q + 1;
            while (q >= 0 && m_data.at(q) >= '0' && m_data.at(q) <= '9')
                --q;
            const qsizetype numStart = q + 1;
            if (numStart == numEnd)
                continue;
            if (q >= 0 && !isPdfWhitespace(uchar(m_data.at(q))))
                continue;
            const int objNum = m_data.mid(numStart, numEnd - numStart).toInt();
            const int objGen = m_data.mid(genStart, genEnd - genStart).toInt();
            PdfXrefEntry entry;
            entry.kind = PdfXrefEntry::InUse;
            entry.offset = numStart;
            entry.gen = objGen;
            m_xref.insert(objNum, entry);
        }
        if (!m_trailer.contains(QStringLiteral("Root"))) {
            QList<int> numbers = m_xref.keys();
            std::sort(numbers.begin(), numbers.end());
            for (int num : numbers) {
                PdfValue obj = object(num);
                if (obj.isStream())
                    obj.type = PdfValue::Dict;
                if (!obj.isDict())
                    continue;
                const PdfValue typeValue = resolve(obj.dict.value(QStringLiteral("Type")));
                if (typeValue.isName() && typeValue.name() == QLatin1String("Catalog")) {
                    PdfValue ref;
                    ref.type = PdfValue::Ref;
                    ref.refNum = num;
                    ref.refGen = 0;
                    m_trailer.insert(QStringLiteral("Root"), ref);
                    break;
                }
            }
        }
        if (!m_trailer.contains(QStringLiteral("Encrypt")) && containsEncryptReference()) {
            PdfValue flag;
            flag.type = PdfValue::Bool;
            flag.boolValue = true;
            m_trailer.insert(QStringLiteral("Encrypt"), flag);
        }
    }

    QHash<int, PdfValue> loadObjectStream(int stmNum, int depth = 0)
    {
        if (m_objStmCache.contains(stmNum))
            return m_objStmCache.value(stmNum);
        m_objStmCache.insert(stmNum, QHash<int, PdfValue>());
        const PdfValue stm = object(stmNum, depth);
        if (!stm.isStream())
            return m_objStmCache.value(stmNum);
        QByteArray content;
        QString decodeError;
        if (!decodeStream(stm, &content, &decodeError))
            return m_objStmCache.value(stmNum);
        const PdfValue nValue = resolve(stm.dict.value(QStringLiteral("N")));
        const PdfValue firstValue = resolve(stm.dict.value(QStringLiteral("First")));
        if (!nValue.isInt() || !firstValue.isInt() || nValue.intValue < 0
            || nValue.intValue > 1000000)
            return m_objStmCache.value(stmNum);
        PdfLexer lexer(content, 0);
        QVector<QPair<int, qint64>> pairs;
        for (qint64 i = 0; i < nValue.intValue; ++i) {
            PdfValue objNumValue;
            PdfValue offsetValue;
            if (!lexer.parseValue(&objNumValue) || !lexer.parseValue(&offsetValue))
                break;
            if (objNumValue.isInt() && offsetValue.isInt())
                pairs.append(qMakePair(int(objNumValue.intValue), offsetValue.intValue));
        }
        QHash<int, PdfValue> objects;
        for (const auto& pair : pairs) {
            const qsizetype itemPos = qsizetype(firstValue.intValue + pair.second);
            if (itemPos < 0 || itemPos >= content.size())
                continue;
            PdfLexer itemLexer(content, itemPos);
            PdfValue value;
            if (itemLexer.parseValue(&value))
                objects.insert(pair.first, value);
        }
        m_objStmCache.insert(stmNum, objects);
        return objects;
    }

    QByteArray m_data;
    QHash<int, PdfXrefEntry> m_xref;
    QMap<QString, PdfValue> m_trailer;
    QHash<int, PdfValue> m_cache;
    QHash<int, QHash<int, PdfValue>> m_objStmCache;
    QSet<qsizetype> m_visitedXref;
    PdfValue m_root;
};

// PDF 字体信息与 ToUnicode CMap
struct PdfCodeRange
{
    int len = 0;
    int lo = 0;
    int hi = 0;
};

struct PdfFont
{
    bool twoByte = false;
    bool isType0 = false;
    bool hasWidths = false;
    double defaultWidth = 0.5;
    QString encoding;
    QHash<int, QString> toUnicode;
    QHash<int, QString> differences;
    QVector<int> codeLens;
    QVector<PdfCodeRange> codeRanges;
    QHash<int, double> widths;
};

PdfFont parsePdfToUnicode(const QByteArray& data)
{
    struct Token
    {
        enum Kind { Hex, Word, Name, ArrayOpen, ArrayClose };
        Kind kind = Word;
        QByteArray bytes;
        QString text;
    };
    QVector<Token> tokens;
    qsizetype i = 0;
    const qsizetype n = data.size();
    while (i < n) {
        const uchar c = uchar(data.at(i));
        if (isPdfWhitespace(c)) {
            ++i;
            continue;
        }
        if (c == '%') {
            while (i < n && data.at(i) != '\r' && data.at(i) != '\n')
                ++i;
            continue;
        }
        if (c == '<') {
            if (i + 1 < n && data.at(i + 1) == '<') {
                i += 2;
                continue;
            }
            const qsizetype j = data.indexOf('>', i + 1);
            if (j < 0)
                break;
            QByteArray digits;
            for (qsizetype k = i + 1; k < j; ++k) {
                const uchar h = uchar(data.at(k));
                if (!isPdfWhitespace(h))
                    digits.append(char(h));
            }
            if (digits.size() % 2)
                digits.append('0');
            Token token;
            token.kind = Token::Hex;
            token.bytes = decodePdfHexDigits(digits);
            tokens.append(token);
            i = j + 1;
            continue;
        }
        if (c == '[') {
            Token token;
            token.kind = Token::ArrayOpen;
            tokens.append(token);
            ++i;
            continue;
        }
        if (c == ']') {
            Token token;
            token.kind = Token::ArrayClose;
            tokens.append(token);
            ++i;
            continue;
        }
        if (c == '(') {
            PdfLexer lexer(data, i);
            PdfValue str;
            if (lexer.parseValue(&str) && str.isString()) {
                Token token;
                token.kind = Token::Hex;
                token.bytes = str.bytes;
                tokens.append(token);
                i = lexer.position();
            } else {
                ++i;
            }
            continue;
        }
        if (c == '/') {
            PdfLexer lexer(data, i);
            PdfValue name;
            if (lexer.parseValue(&name) && name.isName()) {
                Token token;
                token.kind = Token::Name;
                token.text = name.name();
                tokens.append(token);
                i = lexer.position();
            } else {
                ++i;
            }
            continue;
        }
        qsizetype j = i;
        while (j < n) {
            const uchar ch = uchar(data.at(j));
            if (isPdfWhitespace(ch) || ch == '<' || ch == '>' || ch == '[' || ch == ']'
                || ch == '(' || ch == ')' || ch == '/' || ch == '%')
                break;
            ++j;
        }
        if (j == i) {
            ++i;
            continue;
        }
        Token token;
        token.kind = Token::Word;
        token.text = QString::fromLatin1(data.mid(i, j - i));
        tokens.append(token);
        i = j;
    }

    PdfFont font;
    qsizetype k = 0;
    const qsizetype nt = tokens.size();
    while (k < nt) {
        const Token& token = tokens.at(k);
        if (token.kind == Token::Word && token.text == QLatin1String("begincodespacerange")) {
            ++k;
            while (k + 1 < nt
                   && !(tokens.at(k).kind == Token::Word
                        && tokens.at(k).text == QLatin1String("endcodespacerange"))) {
                const Token& lo = tokens.at(k);
                const Token& hi = tokens.at(k + 1);
                if (lo.kind == Token::Hex && !lo.bytes.isEmpty()) {
                    const int len = int(lo.bytes.size());
                    const int loVal = pdfBytesToInt(lo.bytes);
                    const int hiVal = hi.kind == Token::Hex ? pdfBytesToInt(hi.bytes) : loVal;
                    if (!font.codeLens.contains(len))
                        font.codeLens.append(len);
                    PdfCodeRange range;
                    range.len = len;
                    range.lo = loVal;
                    range.hi = hiVal;
                    font.codeRanges.append(range);
                }
                k += 2;
            }
            ++k;
            continue;
        }
        if (token.kind == Token::Word && token.text == QLatin1String("beginbfchar")) {
            ++k;
            while (k + 1 < nt
                   && !(tokens.at(k).kind == Token::Word
                        && tokens.at(k).text == QLatin1String("endbfchar"))) {
                const Token& src = tokens.at(k);
                const Token& dst = tokens.at(k + 1);
                if (src.kind == Token::Hex && dst.kind == Token::Hex) {
                    const int code = pdfBytesToInt(src.bytes);
                    if (font.toUnicode.size() < 500000)
                        font.toUnicode.insert(code, pdfHexToUnicode(dst.bytes));
                }
                k += 2;
            }
            ++k;
            continue;
        }
        if (token.kind == Token::Word && token.text == QLatin1String("beginbfrange")) {
            ++k;
            while (k + 2 < nt
                   && !(tokens.at(k).kind == Token::Word
                        && tokens.at(k).text == QLatin1String("endbfrange"))) {
                if (tokens.at(k).kind != Token::Hex || tokens.at(k + 1).kind != Token::Hex) {
                    ++k;
                    continue;
                }
                const int lo = pdfBytesToInt(tokens.at(k).bytes);
                const int hi = pdfBytesToInt(tokens.at(k + 1).bytes);
                k += 2;
                if (k < nt && tokens.at(k).kind == Token::ArrayOpen) {
                    ++k;
                    int code = lo;
                    while (k < nt && tokens.at(k).kind != Token::ArrayClose) {
                        if (tokens.at(k).kind == Token::Hex && code <= hi
                            && font.toUnicode.size() < 500000)
                            font.toUnicode.insert(code, pdfHexToUnicode(tokens.at(k).bytes));
                        ++code;
                        ++k;
                    }
                    if (k < nt && tokens.at(k).kind == Token::ArrayClose)
                        ++k;
                } else if (k < nt && tokens.at(k).kind == Token::Hex) {
                    const QByteArray dst = tokens.at(k).bytes;
                    ++k;
                    const int count = int(qMin<qint64>(qint64(hi) - lo + 1, 65536));
                    if (dst.size() >= 2 && count > 0) {
                        QVector<ushort> units;
                        for (qsizetype j = 0; j + 1 < dst.size(); j += 2)
                            units.append(ushort((int(uchar(dst.at(j))) << 8)
                                                | int(uchar(dst.at(j + 1)))));
                        for (int off = 0; off < count; ++off) {
                            if (font.toUnicode.size() >= 500000)
                                break;
                            QVector<ushort> us = units;
                            us[us.size() - 1] = ushort((int(us.at(us.size() - 1)) + off) & 0xFFFF);
                            QString str;
                            for (ushort u : us)
                                str.append(QChar(u));
                            font.toUnicode.insert(lo + off, str);
                        }
                    }
                } else {
                    ++k;
                }
            }
            ++k;
            continue;
        }
        ++k;
    }
    return font;
}

struct PdfGlyphEntry
{
    const char* name;
    const char* value;
};

const PdfGlyphEntry kPdfGlyphs[] = {
    {"space", " "}, {"exclam", "!"}, {"quotedbl", "\""}, {"numbersign", "#"},
    {"dollar", "$"}, {"percent", "%"}, {"ampersand", "&"}, {"quotesingle", "'"},
    {"parenleft", "("}, {"parenright", ")"}, {"asterisk", "*"}, {"plus", "+"},
    {"comma", ","}, {"hyphen", "-"}, {"minus", "\u2212"}, {"period", "."},
    {"slash", "/"}, {"zero", "0"}, {"one", "1"}, {"two", "2"}, {"three", "3"},
    {"four", "4"}, {"five", "5"}, {"six", "6"}, {"seven", "7"}, {"eight", "8"},
    {"nine", "9"}, {"colon", ":"}, {"semicolon", ";"}, {"less", "<"},
    {"equal", "="}, {"greater", ">"}, {"question", "?"}, {"at", "@"},
    {"bracketleft", "["}, {"backslash", "\\"}, {"bracketright", "]"},
    {"asciicircum", "^"}, {"underscore", "_"}, {"grave", "`"}, {"braceleft", "{"},
    {"bar", "|"}, {"braceright", "}"}, {"asciitilde", "~"}, {"quoteleft", "\u2018"},
    {"quoteright", "\u2019"}, {"quotedblleft", "\u201c"}, {"quotedblright", "\u201d"},
    {"quotedblbase", "\u201e"}, {"quotesinglbase", "\u201a"},
    {"guilsinglleft", "\u2039"}, {"guilsinglright", "\u203a"},
    {"guillemotleft", "\u00ab"}, {"guillemotright", "\u00bb"},
    {"endash", "\u2013"}, {"emdash", "\u2014"}, {"bullet", "\u2022"},
    {"ellipsis", "\u2026"}, {"dagger", "\u2020"}, {"daggerdbl", "\u2021"},
    {"perthousand", "\u2030"}, {"trademark", "\u2122"}, {"copyright", "\u00a9"},
    {"registered", "\u00ae"}, {"degree", "\u00b0"}, {"plusminus", "\u00b1"},
    {"multiply", "\u00d7"}, {"divide", "\u00f7"}, {"section", "\u00a7"},
    {"paragraph", "\u00b6"}, {"sterling", "\u00a3"}, {"yen", "\u00a5"},
    {"cent", "\u00a2"}, {"Euro", "\u20ac"}, {"currency", "\u00a4"},
    {"brokenbar", "\u00a6"}, {"dieresis", "\u00a8"}, {"acute", "\u00b4"},
    {"cedilla", "\u00b8"}, {"ordfeminine", "\u00aa"}, {"ordmasculine", "\u00ba"},
    {"logicalnot", "\u00ac"}, {"macron", "\u00af"}, {"mu", "\u00b5"},
    {"onesuperior", "\u00b9"}, {"twosuperior", "\u00b2"}, {"threesuperior", "\u00b3"},
    {"onequarter", "\u00bc"}, {"onehalf", "\u00bd"}, {"threequarters", "\u00be"},
    {"questiondown", "\u00bf"}, {"exclamdown", "\u00a1"}, {"germandbls", "\u00df"},
    {"ae", "\u00e6"}, {"AE", "\u00c6"}, {"oe", "\u0153"}, {"OE", "\u0152"},
    {"oslash", "\u00f8"}, {"Oslash", "\u00d8"}, {"aring", "\u00e5"},
    {"Aring", "\u00c5"}, {"ccedilla", "\u00e7"}, {"Ccedilla", "\u00c7"},
    {"eacute", "\u00e9"}, {"egrave", "\u00e8"}, {"ecircumflex", "\u00ea"},
    {"edieresis", "\u00eb"}, {"aacute", "\u00e1"}, {"agrave", "\u00e0"},
    {"acircumflex", "\u00e2"}, {"adieresis", "\u00e4"}, {"atilde", "\u00e3"},
    {"iacute", "\u00ed"}, {"igrave", "\u00ec"}, {"icircumflex", "\u00ee"},
    {"idieresis", "\u00ef"}, {"oacute", "\u00f3"}, {"ograve", "\u00f2"},
    {"ocircumflex", "\u00f4"}, {"odieresis", "\u00f6"}, {"otilde", "\u00f5"},
    {"uacute", "\u00fa"}, {"ugrave", "\u00f9"}, {"ucircumflex", "\u00fb"},
    {"udieresis", "\u00fc"}, {"ntilde", "\u00f1"}, {"yacute", "\u00fd"},
    {"ydieresis", "\u00ff"}, {"fi", "fi"}, {"fl", "fl"}, {"ff", "ff"},
    {"ffi", "ffi"}, {"ffl", "ffl"}, {"nbspace", " "}, {"sfthyphen", "-"},
    {"dotlessi", "\u0131"}, {"Lslash", "\u0141"}, {"lslash", "\u0142"},
    {"Zcaron", "\u017d"}, {"zcaron", "\u017e"}, {"Scaron", "\u0160"},
    {"scaron", "\u0161"}, {"Ydieresis", "\u0178"}, {"Eth", "\u00d0"},
    {"eth", "\u00f0"}, {"Thorn", "\u00de"}, {"thorn", "\u00fe"},
    {"circumflex", "\u02c6"}, {"tilde", "\u02dc"}, {"breve", "\u02d8"},
    {"dotaccent", "\u02d9"}, {"ring", "\u02da"}, {"ogonek", "\u02db"},
    {"caron", "\u02c7"}, {"hungarumlaut", "\u02dd"},
};

QString pdfGlyphToUnicode(const QString& name)
{
    for (const PdfGlyphEntry& entry : kPdfGlyphs) {
        if (name == QLatin1String(entry.name))
            return QString::fromUtf8(entry.value);
    }
    if (name.startsWith(QLatin1String("uni")) && name.size() >= 7) {
        bool ok = false;
        const uint v = name.mid(3, 4).toUInt(&ok, 16);
        if (ok)
            return QString(QChar(ushort(v)));
    }
    if (name.startsWith(QLatin1Char('u')) && name.size() >= 5 && name.size() <= 7) {
        bool ok = false;
        const uint v = name.mid(1).toUInt(&ok, 16);
        if (ok && v <= 0x10FFFF) {
            if (v <= 0xFFFF)
                return QString(QChar(ushort(v)));
            const uint u = v - 0x10000;
            QString out;
            out.append(QChar(ushort(0xD800 + (u >> 10))));
            out.append(QChar(ushort(0xDC00 + (u & 0x3FF))));
            return out;
        }
    }
    if (name.size() == 1)
        return name;
    return QString();
}

QString pdfFallbackSingle(int code, const PdfFont& font)
{
    if (font.differences.contains(code))
        return font.differences.value(code);
    const uchar byte = uchar(code & 0xFF);
    if (font.encoding == QLatin1String("MacRomanEncoding")) {
        static const ushort kMacRoman[128] = {
            0x00C4, 0x00C5, 0x00C7, 0x00C9, 0x00D1, 0x00D6, 0x00DC, 0x00E1,
            0x00E0, 0x00E2, 0x00E4, 0x00E3, 0x00E5, 0x00E7, 0x00E9, 0x00E8,
            0x00EA, 0x00EB, 0x00ED, 0x00EC, 0x00EE, 0x00EF, 0x00F1, 0x00F3,
            0x00F2, 0x00F4, 0x00F6, 0x00F5, 0x00FA, 0x00F9, 0x00FB, 0x00FC,
            0x2020, 0x00B0, 0x00A2, 0x00A3, 0x00A7, 0x2022, 0x00B6, 0x00DF,
            0x00AE, 0x00A9, 0x2122, 0x00B4, 0x00A8, 0x2260, 0x00C6, 0x00D8,
            0x221E, 0x00B1, 0x2264, 0x2265, 0x00A5, 0x00B5, 0x2202, 0x2211,
            0x220F, 0x03C0, 0x222B, 0x00AA, 0x00BA, 0x03A9, 0x00E6, 0x00F8,
            0x00BF, 0x00A1, 0x00AC, 0x221A, 0x0192, 0x2248, 0x2206, 0x00AB,
            0x00BB, 0x2026, 0x00A0, 0x00C0, 0x00C3, 0x00D5, 0x0152, 0x0153,
            0x2013, 0x2014, 0x201C, 0x201D, 0x2018, 0x2019, 0x00F7, 0x25CA,
            0x00FF, 0x0178, 0x2044, 0x20AC, 0x2039, 0x203A, 0xFB01, 0xFB02,
            0x2021, 0x00B7, 0x201A, 0x201E, 0x2030, 0x00C2, 0x00CA, 0x00C1,
            0x00CB, 0x00C8, 0x00CD, 0x00CE, 0x00CF, 0x00CC, 0x00D3, 0x00D4,
            0xF8FF, 0x00D2, 0x00DA, 0x00DB, 0x00D9, 0x0131, 0x02C6, 0x02DC,
            0x00AF, 0x02D8, 0x02D9, 0x02DA, 0x00B8, 0x02DD, 0x02DB, 0x02C7,
        };
        if (byte >= 0x80)
            return QChar(kMacRoman[byte - 0x80]);
        return QChar(ushort(byte));
    }
    if (font.encoding == QLatin1String("StandardEncoding")) {
        if (byte == 0x27)
            return QChar(0x2019);
        if (byte == 0x60)
            return QChar(0x2018);
        return QChar(ushort(byte));
    }
    return cp1252Char(byte);
}

// 2x3 矩阵相乘（PDF 约定 [a b c d e f]）
void pdfMatMul(const double a[6], const double b[6], double out[6])
{
    out[0] = a[0] * b[0] + a[1] * b[2];
    out[1] = a[0] * b[1] + a[1] * b[3];
    out[2] = a[2] * b[0] + a[3] * b[2];
    out[3] = a[2] * b[1] + a[3] * b[3];
    out[4] = a[4] * b[0] + a[5] * b[2] + b[4];
    out[5] = a[4] * b[1] + a[5] * b[3] + b[5];
}

// 从内容流中提取文字：解析 Tj/TJ/Td/Tm 等文本操作符并还原为行文本。
class PdfTextExtractor
{
public:
    explicit PdfTextExtractor(PdfDocument& document)
        : m_doc(document)
    {
    }

    bool extract(QString* result, QString* error)
    {
        const PdfValue root = m_doc.root();
        QVector<PdfPage> pages;
        QSet<int> seen;
        collectPages(root.dict.value(QStringLiteral("Pages")), PdfValue(), pages, 0, seen);
        for (const PdfPage& page : pages)
            extractPage(page);
        if (!m_current.trimmed().isEmpty())
            flushLine();
        const QString text = m_lines.join(QLatin1Char('\n'));
        if (text.trimmed().isEmpty()) {
            if (error)
                *error = QStringLiteral(
                    "No extractable text found in PDF file (it may contain only images or "
                    "scanned pages).");
            return false;
        }
        if (result)
            *result = text;
        return true;
    }

private:
    struct PdfPage
    {
        PdfValue page;
        PdfValue resources;
    };

    struct GraphicsState
    {
        QString fontName;
        double fontSize = 0.0;
        double leading = 0.0;
    };

    PdfFont buildFont(const PdfValue& fontRef)
    {
        PdfFont font;
        const PdfValue resolved = m_doc.resolve(fontRef);
        if (!resolved.isDict())
            return font;
        const PdfValue subtype = m_doc.resolve(resolved.dict.value(QStringLiteral("Subtype")));
        if (subtype.isName() && subtype.name() == QLatin1String("Type0")) {
            font.isType0 = true;
            font.twoByte = true;
        }
        const PdfValue toUnicode = m_doc.resolve(resolved.dict.value(QStringLiteral("ToUnicode")));
        if (toUnicode.isStream()) {
            QByteArray cmapData;
            QString decodeError;
            if (m_doc.decodeStream(toUnicode, &cmapData, &decodeError)) {
                const PdfFont cmap = parsePdfToUnicode(cmapData);
                font.toUnicode = cmap.toUnicode;
                font.codeLens = cmap.codeLens;
                font.codeRanges = cmap.codeRanges;
            }
        }
        const PdfValue encoding = m_doc.resolve(resolved.dict.value(QStringLiteral("Encoding")));
        if (encoding.isName()) {
            font.encoding = encoding.name();
        } else if (encoding.isDict()) {
            const PdfValue base = m_doc.resolve(encoding.dict.value(QStringLiteral("BaseEncoding")));
            if (base.isName())
                font.encoding = base.name();
            const PdfValue diffs = m_doc.resolve(encoding.dict.value(QStringLiteral("Differences")));
            if (diffs.isArray()) {
                int code = 0;
                for (const PdfValue& item : diffs.array) {
                    const PdfValue entry = m_doc.resolve(item);
                    if (entry.isInt()) {
                        code = int(entry.intValue);
                    } else if (entry.isName()) {
                        const QString unicode = pdfGlyphToUnicode(entry.name());
                        if (!unicode.isNull())
                            font.differences.insert(code, unicode);
                        ++code;
                    }
                }
            }
        }
        if (font.twoByte && font.codeLens.isEmpty())
            font.codeLens.append(2);
        if (!font.twoByte && font.codeLens.isEmpty())
            font.codeLens.append(1);
        if (font.isType0) {
            const PdfValue descendants = m_doc.resolve(
                resolved.dict.value(QStringLiteral("DescendantFonts")));
            if (descendants.isArray() && !descendants.array.isEmpty()) {
                const PdfValue descendant = m_doc.resolve(descendants.array.at(0));
                if (descendant.isDict()) {
                    const PdfValue dw = m_doc.resolve(descendant.dict.value(QStringLiteral("DW")));
                    if (dw.isNumber() && dw.toDouble() > 0) {
                        font.defaultWidth = dw.toDouble() / 1000.0;
                        font.hasWidths = true;
                    }
                    const PdfValue wArray = m_doc.resolve(descendant.dict.value(QStringLiteral("W")));
                    if (wArray.isArray()) {
                        const QVector<PdfValue>& items = wArray.array;
                        int i = 0;
                        while (i < items.size()) {
                            const PdfValue first = m_doc.resolve(items.at(i));
                            if (!first.isInt()) {
                                ++i;
                                continue;
                            }
                            if (i + 1 < items.size()
                                && m_doc.resolve(items.at(i + 1)).isArray()) {
                                const PdfValue arr = m_doc.resolve(items.at(i + 1));
                                for (int j = 0; j < arr.array.size(); ++j) {
                                    const PdfValue wv = m_doc.resolve(arr.array.at(j));
                                    if (wv.isNumber())
                                        font.widths.insert(int(first.intValue) + j,
                                                           wv.toDouble() / 1000.0);
                                }
                                i += 2;
                            } else if (i + 2 < items.size()) {
                                const PdfValue last = m_doc.resolve(items.at(i + 1));
                                const PdfValue wv = m_doc.resolve(items.at(i + 2));
                                if (last.isInt() && wv.isNumber()) {
                                    const qint64 lo = first.intValue;
                                    const qint64 hi = qMin<qint64>(last.intValue, lo + 65535);
                                    for (qint64 c = lo; c <= hi; ++c)
                                        font.widths.insert(int(c), wv.toDouble() / 1000.0);
                                }
                                i += 3;
                            } else {
                                ++i;
                            }
                        }
                        font.hasWidths = true;
                    }
                }
            }
        } else {
            const PdfValue firstChar = m_doc.resolve(
                resolved.dict.value(QStringLiteral("FirstChar")));
            const PdfValue widths = m_doc.resolve(resolved.dict.value(QStringLiteral("Widths")));
            if (firstChar.isInt() && widths.isArray()) {
                for (int j = 0; j < widths.array.size(); ++j) {
                    const PdfValue wv = m_doc.resolve(widths.array.at(j));
                    if (wv.isNumber())
                        font.widths.insert(int(firstChar.intValue) + j, wv.toDouble() / 1000.0);
                }
                font.hasWidths = true;
                font.defaultWidth = 0.0;
            }
        }
        return font;
    }

    PdfFont fontFor(const PdfValue& resources, const QString& name,
                    QHash<QString, PdfFont>& cache)
    {
        const auto it = cache.constFind(name);
        if (it != cache.constEnd())
            return *it;
        PdfFont font;
        if (resources.isDict()) {
            const PdfValue fonts = m_doc.resolve(resources.dict.value(QStringLiteral("Font")));
            if (fonts.isDict()) {
                const auto fontIt = fonts.dict.constFind(name);
                if (fontIt != fonts.dict.constEnd())
                    font = buildFont(*fontIt);
            }
        }
        cache.insert(name, font);
        return font;
    }

    QVector<QPair<int, int>> splitCodes(const QByteArray& raw, const PdfFont& font) const
    {
        QVector<QPair<int, int>> out;
        QVector<int> lens;
        if (font.twoByte) {
            if (!font.codeLens.isEmpty()) {
                lens = font.codeLens;
                std::sort(lens.begin(), lens.end());
            } else {
                lens.append(2);
            }
        } else {
            lens.append(1);
        }
        qsizetype i = 0;
        const qsizetype n = raw.size();
        while (i < n) {
            int chosen = 0;
            for (int len : lens) {
                if (i + len > n)
                    continue;
                if (!font.codeRanges.isEmpty()) {
                    const int value = pdfBytesToInt(raw.mid(i, len));
                    bool inRange = false;
                    for (const PdfCodeRange& range : font.codeRanges) {
                        if (range.len == len && value >= range.lo && value <= range.hi) {
                            inRange = true;
                            break;
                        }
                    }
                    if (!inRange)
                        continue;
                }
                chosen = len;
                break;
            }
            if (chosen == 0)
                chosen = lens.first();
            if (i + chosen > n)
                break;
            const int code = pdfBytesToInt(raw.mid(i, chosen));
            out.append(qMakePair(code, chosen));
            i += chosen;
        }
        return out;
    }

    QString decodeString(const QByteArray& raw, const PdfFont& font) const
    {
        QString out;
        if (!font.toUnicode.isEmpty()) {
            const QVector<QPair<int, int>> codes = splitCodes(raw, font);
            for (const auto& item : codes) {
                const auto it = font.toUnicode.constFind(item.first);
                if (it != font.toUnicode.constEnd())
                    out.append(*it);
                else if (item.second == 1)
                    out.append(pdfFallbackSingle(item.first, font));
            }
        } else if (font.twoByte) {
            for (qsizetype i = 0; i + 1 < raw.size(); i += 2) {
                const int code = pdfBytesToInt(raw.mid(i, 2));
                if (font.differences.contains(code)) {
                    out.append(font.differences.value(code));
                } else if ((code >= 0x20 && code < 0xD800) || (code >= 0xE000 && code <= 0xFFFD)) {
                    out.append(QChar(ushort(code)));
                }
            }
        } else {
            for (qsizetype i = 0; i < raw.size(); ++i)
                out.append(pdfFallbackSingle(uchar(raw.at(i)), font));
        }
        return out;
    }

    double charEm(int code) const
    {
        if (code < 0)
            return 0.5;
        if (code >= 0x2E80 || (code >= 0xFF00 && code <= 0xFFEF))
            return 1.0;
        static const char* const kNarrow = " ilI.,;:'!|`";
        if (code < 128 && std::strchr(kNarrow, code) != nullptr && code != 0)
            return 0.28;
        return 0.5;
    }

    double advanceEm(const QByteArray& raw, const PdfFont& font, const QString& text) const
    {
        double total = 0.0;
        if (font.hasWidths) {
            const QVector<QPair<int, int>> codes = splitCodes(raw, font);
            for (const auto& item : codes) {
                const auto it = font.widths.constFind(item.first);
                if (it != font.widths.constEnd()) {
                    total += *it;
                } else if (font.isType0) {
                    total += font.defaultWidth;
                } else {
                    total += charEm(item.second == 1 ? item.first : -1);
                }
            }
            return total;
        }
        for (const QChar ch : text)
            total += charEm(int(ch.unicode()));
        return total;
    }

    void flushLine()
    {
        QString line = m_current;
        while (line.endsWith(QLatin1Char(' ')) || line.endsWith(QLatin1Char('\t')))
            line.chop(1);
        if (!line.isEmpty())
            m_lines.append(line);
        m_current.clear();
    }

    void emitText(const QString& text, double x, double y, double size, double widthPx)
    {
        if (text.isEmpty())
            return;
        m_totalChars += text.size();
        if (m_totalChars > 20000000)
            return;
        if (!m_havePosition) {
            m_havePosition = true;
            m_lastY = y;
            m_current.append(text);
            m_lastEndX = x + widthPx;
            return;
        }
        if (std::fabs(y - m_lastY) > qMax(1.0, 0.35 * size)) {
            flushLine();
            m_lastY = y;
            m_current = text;
            m_lastEndX = x + widthPx;
            return;
        }
        const double gap = x - m_lastEndX;
        if (gap > 0.15 * size && !m_current.isEmpty() && !m_current.endsWith(QLatin1Char(' '))
            && !text.startsWith(QLatin1Char(' '))) {
            m_current.append(QLatin1Char(' '));
        }
        m_current.append(text);
        m_lastEndX = x + widthPx;
    }

    void showText(const PdfValue& operand, const PdfValue& resources, const QString& fontName,
                  double fontSize, double tm[6], QHash<QString, PdfFont>& fontCache)
    {
        if (!operand.isString())
            return;
        const QByteArray raw = operand.bytes;
        const PdfFont font = fontFor(resources, fontName, fontCache);
        const QString decoded = decodeString(raw, font);
        if (decoded.isEmpty())
            return;
        QString text;
        text.reserve(decoded.size());
        for (const QChar ch : decoded) {
            if (ch.unicode() >= 0x20 || ch.unicode() == '\t')
                text.append(ch);
        }
        if (text.isEmpty())
            return;
        const double x = tm[4];
        const double y = tm[5];
        double scale = std::fabs(tm[0]);
        if (scale < 1e-6)
            scale = std::fabs(tm[3]);
        double size = fontSize * scale;
        if (size <= 0)
            size = 1.0;
        const double widthPx = advanceEm(raw, font, text) * size;
        emitText(text, x, y, size, widthPx);
        tm[4] += widthPx;
    }

    void extractContent(const QByteArray& content, const PdfValue& resources,
                        QHash<QString, PdfFont>& fontCache, int depth)
    {
        if (depth > 8)
            return;
        PdfLexer lexer(content, 0);
        double tm[6] = {1.0, 0.0, 0.0, 1.0, 0.0, 0.0};
        double tlm[6] = {1.0, 0.0, 0.0, 1.0, 0.0, 0.0};
        QString fontName;
        double fontSize = 0.0;
        double leading = 0.0;
        QVector<GraphicsState> stack;
        QVector<PdfValue> operands;
        const qsizetype n = content.size();
        for (;;) {
            lexer.skipWhitespace();
            if (lexer.position() >= n)
                break;
            const uchar c = uchar(content.at(lexer.position()));
            if (c == '+' || c == '-' || c == '.' || (c >= '0' && c <= '9') || c == '/'
                || c == '[' || c == '(' || c == '<') {
                PdfValue value;
                if (!lexer.parseValue(&value)) {
                    lexer.setPosition(lexer.position() + 1);
                    continue;
                }
                operands.append(value);
                continue;
            }
            if (c == ')' || c == '>' || c == ']' || c == '}') {
                lexer.setPosition(lexer.position() + 1);
                continue;
            }
            const QString op = lexer.parseKeyword();
            if (op.isEmpty()) {
                lexer.setPosition(lexer.position() + 1);
                continue;
            }
            if (op == QLatin1String("BI")) {
                // 跳过内联图像：BI ... ID <二进制数据> EI
                qsizetype idPos = -1;
                qsizetype searchFrom = lexer.position();
                while (searchFrom < n) {
                    const qsizetype idx = content.indexOf(QByteArrayLiteral("ID"), searchFrom);
                    if (idx < 0)
                        break;
                    if (idx > 0 && isPdfWhitespace(uchar(content.at(idx - 1))) && idx + 2 < n
                        && isPdfWhitespace(uchar(content.at(idx + 2)))) {
                        idPos = idx + 3;
                        break;
                    }
                    searchFrom = idx + 2;
                }
                if (idPos < 0)
                    break;
                qsizetype eiPos = -1;
                qsizetype s = idPos;
                while (s + 1 < n) {
                    const qsizetype idx = content.indexOf(QByteArrayLiteral("EI"), s);
                    if (idx < 0)
                        break;
                    const bool leftOk = idx > 0 && isPdfWhitespace(uchar(content.at(idx - 1)));
                    const bool rightOk = idx + 2 >= n
                                         || isPdfWhitespace(uchar(content.at(idx + 2)));
                    if (leftOk && rightOk) {
                        eiPos = idx + 2;
                        break;
                    }
                    s = idx + 2;
                }
                if (eiPos < 0)
                    break;
                lexer.setPosition(eiPos);
                operands.clear();
                continue;
            }
            ++m_opCount;
            if (m_opCount > 3000000)
                break;
            if (op == QLatin1String("q")) {
                GraphicsState state;
                state.fontName = fontName;
                state.fontSize = fontSize;
                state.leading = leading;
                stack.append(state);
            } else if (op == QLatin1String("Q")) {
                if (!stack.isEmpty()) {
                    const GraphicsState state = stack.takeLast();
                    fontName = state.fontName;
                    fontSize = state.fontSize;
                    leading = state.leading;
                }
            } else if (op == QLatin1String("BT")) {
                const double identity[6] = {1.0, 0.0, 0.0, 1.0, 0.0, 0.0};
                std::memcpy(tm, identity, sizeof(tm));
                std::memcpy(tlm, identity, sizeof(tlm));
            } else if (op == QLatin1String("Tf")) {
                if (operands.size() >= 2) {
                    const PdfValue& nameOperand = operands.at(operands.size() - 2);
                    const PdfValue& sizeOperand = operands.at(operands.size() - 1);
                    if (nameOperand.isName())
                        fontName = nameOperand.name();
                    if (sizeOperand.isNumber())
                        fontSize = sizeOperand.toDouble();
                }
            } else if (op == QLatin1String("Tm") && operands.size() >= 6) {
                double matrix[6] = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
                bool ok = true;
                for (int i = 0; i < 6; ++i) {
                    const PdfValue& item = operands.at(operands.size() - 6 + i);
                    if (!item.isNumber()) {
                        ok = false;
                        break;
                    }
                    matrix[i] = item.toDouble();
                }
                if (ok) {
                    std::memcpy(tm, matrix, sizeof(tm));
                    std::memcpy(tlm, matrix, sizeof(tlm));
                }
            } else if ((op == QLatin1String("Td") || op == QLatin1String("TD"))
                       && operands.size() >= 2) {
                const PdfValue& txOperand = operands.at(operands.size() - 2);
                const PdfValue& tyOperand = operands.at(operands.size() - 1);
                if (txOperand.isNumber() && tyOperand.isNumber()) {
                    const double tx = txOperand.toDouble();
                    const double ty = tyOperand.toDouble();
                    if (op == QLatin1String("TD"))
                        leading = -ty;
                    const double translate[6] = {1.0, 0.0, 0.0, 1.0, tx, ty};
                    double result[6];
                    pdfMatMul(translate, tlm, result);
                    std::memcpy(tlm, result, sizeof(tlm));
                    std::memcpy(tm, result, sizeof(tm));
                }
            } else if (op == QLatin1String("T*")) {
                const double translate[6] = {1.0, 0.0, 0.0, 1.0, 0.0, -leading};
                double result[6];
                pdfMatMul(translate, tlm, result);
                std::memcpy(tlm, result, sizeof(tlm));
                std::memcpy(tm, result, sizeof(tm));
            } else if (op == QLatin1String("TL") && !operands.isEmpty()) {
                if (operands.last().isNumber())
                    leading = operands.last().toDouble();
            } else if (op == QLatin1String("Tj") && !operands.isEmpty()) {
                showText(operands.last(), resources, fontName, fontSize, tm, fontCache);
            } else if (op == QLatin1String("TJ") && !operands.isEmpty()) {
                const PdfValue& arrayOperand = operands.last();
                if (arrayOperand.isArray()) {
                    for (const PdfValue& item : arrayOperand.array) {
                        if (item.isString()) {
                            showText(item, resources, fontName, fontSize, tm, fontCache);
                        } else if (item.isNumber()) {
                            const double scale = qMax(0.01, std::fabs(tm[0]));
                            tm[4] -= item.toDouble() / 1000.0 * fontSize * scale;
                        }
                    }
                }
            } else if ((op == QLatin1String("'") || op == QLatin1String("\""))
                       && !operands.isEmpty()) {
                const double translate[6] = {1.0, 0.0, 0.0, 1.0, 0.0, -leading};
                double result[6];
                pdfMatMul(translate, tlm, result);
                std::memcpy(tlm, result, sizeof(tlm));
                std::memcpy(tm, result, sizeof(tm));
                showText(operands.last(), resources, fontName, fontSize, tm, fontCache);
            } else if (op == QLatin1String("Do") && !operands.isEmpty()) {
                const PdfValue& nameOperand = operands.last();
                if (nameOperand.isName() && resources.isDict()) {
                    const PdfValue xobjects = m_doc.resolve(
                        resources.dict.value(QStringLiteral("XObject")));
                    if (xobjects.isDict()) {
                        const auto it = xobjects.dict.constFind(nameOperand.name());
                        if (it != xobjects.dict.constEnd()) {
                            const PdfValue xobject = m_doc.resolve(*it);
                            if (xobject.isStream()) {
                                const PdfValue subtype = m_doc.resolve(
                                    xobject.dict.value(QStringLiteral("Subtype")));
                                if (subtype.isName()
                                    && subtype.name() == QLatin1String("Form")) {
                                    QByteArray formData;
                                    QString decodeError;
                                    if (m_doc.decodeStream(xobject, &formData, &decodeError)
                                        && !formData.isEmpty()) {
                                        PdfValue formResources = m_doc.resolve(
                                            xobject.dict.value(QStringLiteral("Resources")));
                                        if (!formResources.isDict())
                                            formResources = resources;
                                        QHash<QString, PdfFont> formFonts;
                                        extractContent(formData, formResources, formFonts,
                                                       depth + 1);
                                    }
                                }
                            }
                        }
                    }
                }
            }
            operands.clear();
        }
    }

    void extractPage(const PdfPage& page)
    {
        if (!page.page.isDict())
            return;
        const PdfValue contents = m_doc.resolve(
            page.page.dict.value(QStringLiteral("Contents")));
        if (contents.isNull())
            return;
        QVector<PdfValue> streams;
        if (contents.isArray()) {
            for (const PdfValue& item : contents.array) {
                const PdfValue stream = m_doc.resolve(item);
                if (stream.isStream())
                    streams.append(stream);
            }
        } else if (contents.isStream()) {
            streams.append(contents);
        }
        const PdfValue resources = page.resources.isDict() ? page.resources : PdfValue();
        QHash<QString, PdfFont> fontCache;
        for (const PdfValue& stream : streams) {
            QByteArray data;
            QString decodeError;
            if (!m_doc.decodeStream(stream, &data, &decodeError))
                continue;
            extractContent(data, resources, fontCache, 0);
        }
    }

    void collectPages(const PdfValue& node, const PdfValue& inheritedResources,
                      QVector<PdfPage>& pages, int depth, QSet<int>& seen)
    {
        if (depth > 64)
            return;
        if (node.isRef()) {
            if (seen.contains(node.refNum))
                return;
            seen.insert(node.refNum);
        }
        const PdfValue resolved = m_doc.resolve(node);
        if (!resolved.isDict())
            return;
        PdfValue resources = inheritedResources;
        if (resolved.dict.contains(QStringLiteral("Resources")))
            resources = m_doc.resolve(resolved.dict.value(QStringLiteral("Resources")));
        const PdfValue kids = m_doc.resolve(resolved.dict.value(QStringLiteral("Kids")));
        if (kids.isArray()) {
            for (const PdfValue& kid : kids.array)
                collectPages(kid, resources, pages, depth + 1, seen);
            return;
        }
        if (resolved.dict.contains(QStringLiteral("Contents"))) {
            PdfPage page;
            page.page = resolved;
            page.resources = resources;
            pages.append(page);
        }
    }

    PdfDocument& m_doc;
    QStringList m_lines;
    QString m_current;
    bool m_havePosition = false;
    double m_lastY = 0.0;
    double m_lastEndX = 0.0;
    qint64 m_totalChars = 0;
    qint64 m_opCount = 0;
};

bool extractPdfText(const QString& path, QString* result, QString* error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    const QByteArray data = file.readAll();
    file.close();
    PdfDocument document;
    if (!document.loadFromData(data, error))
        return false;
    PdfTextExtractor extractor(document);
    return extractor.extract(result, error);
}

} // namespace

bool OfficeTextExtractor::isOfficeFile(const QString& path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QLatin1String("docx") || suffix == QLatin1String("docm")
           || suffix == QLatin1String("xlsx") || suffix == QLatin1String("xlsm")
           || suffix == QLatin1String("pptx") || suffix == QLatin1String("doc")
           || suffix == QLatin1String("xls") || suffix == QLatin1String("ppt")
           || suffix == QLatin1String("pdf");
}

bool OfficeTextExtractor::extract(const QString& path, QString* text, QString* error)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    const bool isOoxml = suffix == QLatin1String("docx") || suffix == QLatin1String("docm")
                         || suffix == QLatin1String("xlsx") || suffix == QLatin1String("xlsm")
                         || suffix == QLatin1String("pptx");
    const bool isDoc = suffix == QLatin1String("doc");
    const bool isXls = suffix == QLatin1String("xls");
    const bool isPpt = suffix == QLatin1String("ppt");
    const bool isPdf = suffix == QLatin1String("pdf");
    if (!isOoxml && !isDoc && !isXls && !isPpt && !isPdf) {
        if (error)
            *error = QStringLiteral("Unsupported file type for text extraction.");
        return false;
    }

    if (isPdf)
        return extractPdfText(path, text, error);

    if (isDoc) {
        CompoundFile compound;
        if (!compound.open(path, error))
            return false;
        QByteArray wordDoc;
        if (!compound.readStream(QStringLiteral("WordDocument"), &wordDoc, error))
            return false;
        const quint16 flags = wordDoc.size() >= 12 ? readU16(wordDoc, 10) : 0;
        const QString tableName = (flags & 0x0200) ? QStringLiteral("1Table")
                                                   : QStringLiteral("0Table");
        QByteArray table;
        QString tableError;
        const bool hasTable = compound.readStream(tableName, &table, &tableError);
        QString result;
        if (!extractDocText(wordDoc, hasTable ? table : QByteArray(), &result, error))
            return false;
        if (text)
            *text = result;
        return true;
    }

    if (isXls) {
        CompoundFile compound;
        if (!compound.open(path, error))
            return false;
        QByteArray workbook;
        if (!compound.readStream(QStringLiteral("Workbook"), &workbook, nullptr)
            && !compound.readStream(QStringLiteral("Book"), &workbook, error)) {
            return false;
        }
        QString result;
        if (!extractXlsText(workbook, &result, error))
            return false;
        if (text)
            *text = result;
        return true;
    }

    if (isPpt) {
        CompoundFile compound;
        if (!compound.open(path, error))
            return false;
        QByteArray docStream;
        if (!compound.readStream(QStringLiteral("PowerPoint Document"), &docStream,
                                 error)) {
            return false;
        }
        QByteArray currentUser;
        compound.readStream(QStringLiteral("CurrentUser"), &currentUser, nullptr);
        QString result;
        if (!extractPptText(docStream, currentUser, &result, error))
            return false;
        if (text)
            *text = result;
        return true;
    }

    ZipArchive archive;
    if (!archive.open(path, error))
        return false;

    QString result;
    if (suffix == QLatin1String("docx") || suffix == QLatin1String("docm")) {
        QByteArray xml;
        if (!archive.readEntry(QStringLiteral("word/document.xml"), &xml, error))
            return false;
        result = extractDocxText(xml);
    } else if (suffix == QLatin1String("pptx")) {
        if (!extractPptxText(archive, &result, error))
            return false;
    } else if (!extractXlsxText(archive, &result, error)) {
        return false;
    }
    if (text)
        *text = result;
    return true;
}

} // namespace qwm
