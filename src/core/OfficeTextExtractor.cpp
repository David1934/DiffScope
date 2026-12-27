// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "OfficeTextExtractor.h"

#include <QByteArray>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMap>
#include <QStringList>
#include <QVector>
#include <QXmlStreamReader>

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
    if (expectedSize < 0 || expectedSize > 512 * 1024 * 1024) {
        if (error)
            *error = QStringLiteral("Invalid compressed entry size.");
        return false;
    }
    BitReader reader(reinterpret_cast<const unsigned char*>(input.constData()),
                     input.size());
    output->clear();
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
    if (output->size() != expectedSize) {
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

} // namespace

bool OfficeTextExtractor::isOfficeFile(const QString& path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QLatin1String("docx") || suffix == QLatin1String("docm")
           || suffix == QLatin1String("xlsx") || suffix == QLatin1String("xlsm")
           || suffix == QLatin1String("pptx") || suffix == QLatin1String("doc")
           || suffix == QLatin1String("xls") || suffix == QLatin1String("ppt");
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
    if (!isOoxml && !isDoc && !isXls && !isPpt) {
        if (error)
            *error = QStringLiteral("Unsupported file type for text extraction.");
        return false;
    }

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
