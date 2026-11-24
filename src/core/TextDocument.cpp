// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "TextDocument.h"

#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStringDecoder>
#include <QStringEncoder>

namespace qwm {
namespace {

// BOM 常量必须用“指针 + 显式长度”构造。若把以 \x00 开头的 C 字符串字面量
// 直接传给 QByteArray::startsWith(const char*)，对端会按 NUL 结尾解析成空串，
// 使 startsWith 对任意数据恒为真，从而把所有文件误判为 UTF-32 BE。
const QByteArray kUtf32BeBom("\x00\x00\xFE\xFF", 4);
const QByteArray kUtf32LeBom("\xFF\xFE\x00\x00", 4);
const QByteArray kUtf8Bom("\xEF\xBB\xBF", 3);
const QByteArray kUtf16LeBom("\xFF\xFE", 2);
const QByteArray kUtf16BeBom("\xFE\xFF", 2);

bool isValidUtf8(const QByteArray& data)
{
    int i = 0;
    const int n = data.size();
    while (i < n) {
        const unsigned char c = static_cast<unsigned char>(data.at(i));
        if (c < 0x80) {
            ++i;
            continue;
        }
        int extra = 0;
        unsigned int cp = 0;
        if ((c & 0xE0) == 0xC0) {
            extra = 1;
            cp = c & 0x1Fu;
        } else if ((c & 0xF0) == 0xE0) {
            extra = 2;
            cp = c & 0x0Fu;
        } else if ((c & 0xF8) == 0xF0) {
            extra = 3;
            cp = c & 0x07u;
        } else {
            return false;
        }
        if (i + extra >= n)
            return false;
        for (int k = 1; k <= extra; ++k) {
            const unsigned char cc = static_cast<unsigned char>(data.at(i + k));
            if ((cc & 0xC0) != 0x80)
                return false;
            cp = (cp << 6) | (cc & 0x3Fu);
        }
        if (extra == 1 && cp < 0x80)
            return false;
        if (extra == 2 && cp < 0x800)
            return false;
        if (extra == 3 && (cp < 0x10000 || cp > 0x10FFFF))
            return false;
        i += extra + 1;
    }
    return true;
}

void appendCodePoint(QString& out, uint cp)
{
    if (cp <= 0xFFFF) {
        out.append(QChar(static_cast<ushort>(cp)));
    } else {
        cp -= 0x10000;
        out.append(QChar(static_cast<ushort>(0xD800 + (cp >> 10))));
        out.append(QChar(static_cast<ushort>(0xDC00 + (cp & 0x3FF))));
    }
}

QString decodeUtf16(const QByteArray& data, bool littleEndian)
{
    QString out;
    const int units = data.size() / 2;
    out.resize(units);
    QChar* dst = out.data();
    for (int i = 0; i < units; ++i) {
        const unsigned char b0 = static_cast<unsigned char>(data.at(2 * i));
        const unsigned char b1 = static_cast<unsigned char>(data.at(2 * i + 1));
        const ushort value = littleEndian ? static_cast<ushort>(b0 | (b1 << 8))
                                          : static_cast<ushort>(b1 | (b0 << 8));
        dst[i] = QChar(value);
    }
    return out;
}

QString decodeUtf32(const QByteArray& data, bool littleEndian)
{
    QString out;
    const int count = data.size() / 4;
    out.reserve(count);
    for (int i = 0; i < count; ++i) {
        const unsigned char b0 = static_cast<unsigned char>(data.at(4 * i));
        const unsigned char b1 = static_cast<unsigned char>(data.at(4 * i + 1));
        const unsigned char b2 = static_cast<unsigned char>(data.at(4 * i + 2));
        const unsigned char b3 = static_cast<unsigned char>(data.at(4 * i + 3));
        const uint cp = littleEndian
            ? (static_cast<uint>(b0) | (static_cast<uint>(b1) << 8)
               | (static_cast<uint>(b2) << 16) | (static_cast<uint>(b3) << 24))
            : (static_cast<uint>(b3) | (static_cast<uint>(b2) << 8)
               | (static_cast<uint>(b1) << 16) | (static_cast<uint>(b0) << 24));
        appendCodePoint(out, cp);
    }
    return out;
}

QByteArray encodeUtf16(const QString& text, bool littleEndian)
{
    QByteArray out;
    const int units = text.size();
    out.reserve(units * 2);
    // Qt 6 的 utf16() 返回 char16_t*/ushort*，不能隐式转成 QChar*，
    // 直接按无符号 16 位整数读取即可。
    const auto* src = text.utf16();
    for (int i = 0; i < units; ++i) {
        const ushort value = static_cast<ushort>(src[i]);
        const char lo = static_cast<char>(value & 0xFF);
        const char hi = static_cast<char>((value >> 8) & 0xFF);
        if (littleEndian) {
            out.append(lo);
            out.append(hi);
        } else {
            out.append(hi);
            out.append(lo);
        }
    }
    return out;
}

QByteArray encodeUtf32(const QString& text, bool littleEndian)
{
    QByteArray out;
    const auto codePoints = text.toUcs4();
    out.reserve(codePoints.size() * 4);
    for (const uint cp : codePoints) {
        const char b0 = static_cast<char>(cp & 0xFF);
        const char b1 = static_cast<char>((cp >> 8) & 0xFF);
        const char b2 = static_cast<char>((cp >> 16) & 0xFF);
        const char b3 = static_cast<char>((cp >> 24) & 0xFF);
        if (littleEndian) {
            out.append(b0);
            out.append(b1);
            out.append(b2);
            out.append(b3);
        } else {
            out.append(b3);
            out.append(b2);
            out.append(b1);
            out.append(b0);
        }
    }
    return out;
}

} // namespace

TextDocument::TextDocument() = default;

TextDocument::TextDocument(const QString& path)
{
    load(path);
}

bool TextDocument::load(const QString& filePath, QString* error, TextEncoding encoding)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }

    const QByteArray data = file.readAll();
    m_fileSize = data.size();
    file.close();

    m_path = QFileInfo(filePath).absoluteFilePath();
    m_binary = looksBinary(data);

    // 调用方指定的编码优先于自动探测。
    const TextEncoding detected = detectEncoding(data, &m_hasBom);
    m_encoding = (encoding == TextEncoding::Auto) ? detected : encoding;
    m_text = decode(data, m_encoding);
    m_lines = splitLines(m_text, &m_eol, nullptr);
    m_modified = false;
    m_exists = true;
    return true;
}

bool TextDocument::loadFromText(const QString& text, const QString& displayName)
{
    m_path = displayName;
    m_text = text;
    m_lines = splitLines(text, &m_eol, nullptr);
    m_encoding = TextEncoding::Utf8;
    m_binary = false;
    m_modified = false;
    m_hasBom = false;
    m_exists = true;
    m_fileSize = text.toUtf8().size();
    return true;
}

bool TextDocument::save(const QString& filePath, QString* error) const
{
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }

    const QString eol = (m_eol == EolStyle::Unknown) ? QStringLiteral("\n") : eolString(m_eol);
    const QByteArray data = encode(joinLines(m_lines, eol), m_encoding);
    if (file.write(data) != data.size()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

bool TextDocument::save(QString* error) const
{
    if (m_path.isEmpty()) {
        if (error)
            *error = QStringLiteral("No file name given.");
        return false;
    }
    return save(m_path, error);
}

void TextDocument::setPath(const QString& path)
{
    m_path = path;
    m_exists = !path.isEmpty();
}

QString TextDocument::fileName() const
{
    if (m_path.isEmpty())
        return QString();
    return QFileInfo(m_path).fileName();
}

QString TextDocument::displayName() const
{
    if (m_path.isEmpty())
        return QStringLiteral("<untitled>");
    return QFileInfo(m_path).fileName();
}

void TextDocument::setText(const QString& text)
{
    m_text = text;
    m_lines = splitLines(text, &m_eol, nullptr);
}

void TextDocument::setLines(const QVector<TextLine>& lines)
{
    m_lines = lines;
    m_text = joinLines(lines, eolString(m_eol));
}

void TextDocument::setPlainLines(const QStringList& lines)
{
    m_lines.clear();
    m_lines.reserve(lines.size());
    for (int i = 0; i < lines.size(); ++i) {
        TextLine line;
        line.text = lines.at(i);
        line.eol = (i + 1 < lines.size()) ? QStringLiteral("\n") : QString();
        m_lines.append(line);
    }
    rebuildFromLines();
}

QStringList TextDocument::plainLines() const
{
    QStringList out;
    out.reserve(m_lines.size());
    for (const TextLine& line : m_lines)
        out.append(line.text);
    return out;
}

bool TextDocument::isReadOnly() const
{
    if (m_path.isEmpty())
        return false;
    const QFileInfo info(m_path);
    return info.exists() && !info.isWritable();
}

QDateTime TextDocument::fileTime() const
{
    if (m_path.isEmpty())
        return QDateTime();
    return QFileInfo(m_path).lastModified();
}

void TextDocument::rebuildFromLines()
{
    m_text = joinLines(m_lines, eolString(m_eol));
}

QVector<TextLine> TextDocument::splitLines(const QString& text, EolStyle* eol,
                                           bool* mixed)
{
    QVector<TextLine> lines;
    int lf = 0;
    int crlf = 0;
    int cr = 0;
    int start = 0;
    const int n = text.size();

    for (int i = 0; i < n; ++i) {
        const QChar c = text.at(i);
        if (c == QLatin1Char('\n')) {
            lines.append(TextLine(text.mid(start, i - start), QStringLiteral("\n")));
            ++lf;
            start = i + 1;
        } else if (c == QLatin1Char('\r')) {
            if (i + 1 < n && text.at(i + 1) == QLatin1Char('\n')) {
                lines.append(TextLine(text.mid(start, i - start), QStringLiteral("\r\n")));
                ++crlf;
                ++i;
                start = i + 1;
            } else {
                lines.append(TextLine(text.mid(start, i - start), QStringLiteral("\r")));
                ++cr;
                start = i + 1;
            }
        }
    }
    if (start < n)
        lines.append(TextLine(text.mid(start), QString()));

    if (eol) {
        if (crlf > 0 && crlf >= lf && crlf >= cr)
            *eol = EolStyle::CrLf;
        else if (lf > 0 && lf >= cr)
            *eol = EolStyle::Lf;
        else if (cr > 0)
            *eol = EolStyle::Cr;
        else
            *eol = EolStyle::Unknown;
    }
    if (mixed)
        *mixed = ((lf > 0 ? 1 : 0) + (crlf > 0 ? 1 : 0) + (cr > 0 ? 1 : 0)) > 1;

    return lines;
}

QString TextDocument::joinLines(const QVector<TextLine>& lines,
                                const QString& forcedEol)
{
    QString out;
    qsizetype total = 0;
    for (const TextLine& line : lines)
        total += line.text.size() + line.eol.size();
    out.reserve(total + 8);

    for (int i = 0; i < lines.size(); ++i) {
        const TextLine& line = lines.at(i);
        out.append(line.text);
        const bool last = (i + 1 == lines.size());
        if (last) {
            if (line.hasEol())
                out.append(forcedEol.isEmpty() ? line.eol : forcedEol);
        } else {
            if (!forcedEol.isEmpty())
                out.append(forcedEol);
            else if (line.hasEol())
                out.append(line.eol);
            else
                out.append(QLatin1Char('\n'));
        }
    }
    return out;
}

bool TextDocument::looksBinary(const QByteArray& data)
{
    if (data.startsWith(kUtf8Bom) || data.startsWith(kUtf16LeBom)
        || data.startsWith(kUtf16BeBom) || data.startsWith(kUtf32BeBom)
        || data.startsWith(kUtf32LeBom)) {
        return false;
    }

    const int limit = qMin(data.size(), 8192);
    int suspicious = 0;
    for (int i = 0; i < limit; ++i) {
        const unsigned char c = static_cast<unsigned char>(data.at(i));
        if (c == 0)
            return true;
        if (c < 9 || (c > 13 && c < 32))
            ++suspicious;
    }
    return limit > 0 && suspicious * 100 > limit * 5;
}

TextEncoding TextDocument::detectEncoding(const QByteArray& data, bool* hasBom)
{
    if (hasBom)
        *hasBom = false;

    if (data.startsWith(kUtf32BeBom)) {
        if (hasBom)
            *hasBom = true;
        return TextEncoding::Utf32BE;
    }
    if (data.startsWith(kUtf32LeBom)) {
        if (hasBom)
            *hasBom = true;
        return TextEncoding::Utf32LE;
    }
    if (data.startsWith(kUtf8Bom)) {
        if (hasBom)
            *hasBom = true;
        return TextEncoding::Utf8Bom;
    }
    if (data.startsWith(kUtf16LeBom)) {
        if (hasBom)
            *hasBom = true;
        return TextEncoding::Utf16LE;
    }
    if (data.startsWith(kUtf16BeBom)) {
        if (hasBom)
            *hasBom = true;
        return TextEncoding::Utf16BE;
    }
    if (data.isEmpty() || isValidUtf8(data))
        return TextEncoding::Utf8;

    // Heuristic for UTF-16 without BOM: many zero bytes on one side.
    if (data.size() >= 4) {
        int zeroEven = 0;
        int zeroOdd = 0;
        const int limit = qMin(data.size(), 4096);
        for (int i = 0; i + 1 < limit; i += 2) {
            if (data.at(i) == 0)
                ++zeroEven;
            if (data.at(i + 1) == 0)
                ++zeroOdd;
        }
        if (zeroEven > limit / 8 && zeroOdd == 0)
            return TextEncoding::Utf16BE;
        if (zeroOdd > limit / 8 && zeroEven == 0)
            return TextEncoding::Utf16LE;
    }

    // 非 UTF-8：尝试 GB18030（覆盖 GBK/GB2312 等中文编码）。
    {
        QStringDecoder decoder("GB18030");
        const QString decoded = decoder.decode(data);
        if (!decoder.hasError() && !decoded.isEmpty())
            return TextEncoding::Gb18030;
    }

    return TextEncoding::System;
}

QString TextDocument::decode(const QByteArray& data, TextEncoding encoding)
{
    QByteArray payload = data;
    switch (encoding) {
    case TextEncoding::Utf8:
    case TextEncoding::Latin1:
    case TextEncoding::System:
    case TextEncoding::Auto:
    case TextEncoding::Gb18030:
        break;
    case TextEncoding::Utf8Bom:
        if (payload.startsWith(kUtf8Bom))
            payload = payload.mid(kUtf8Bom.size());
        break;
    case TextEncoding::Utf16LE:
        if (payload.startsWith(kUtf16LeBom))
            payload = payload.mid(kUtf16LeBom.size());
        break;
    case TextEncoding::Utf16BE:
        if (payload.startsWith(kUtf16BeBom))
            payload = payload.mid(kUtf16BeBom.size());
        break;
    case TextEncoding::Utf32LE:
        if (payload.startsWith(kUtf32LeBom))
            payload = payload.mid(kUtf32LeBom.size());
        break;
    case TextEncoding::Utf32BE:
        if (payload.startsWith(kUtf32BeBom))
            payload = payload.mid(kUtf32BeBom.size());
        break;
    }

    switch (encoding) {
    case TextEncoding::Utf16LE:
        return decodeUtf16(payload, true);
    case TextEncoding::Utf16BE:
        return decodeUtf16(payload, false);
    case TextEncoding::Utf32LE:
        return decodeUtf32(payload, true);
    case TextEncoding::Utf32BE:
        return decodeUtf32(payload, false);
    case TextEncoding::Latin1:
        return QString::fromLatin1(payload);
    case TextEncoding::Gb18030: {
        QStringDecoder decoder("GB18030");
        return decoder.decode(payload);
    }
    case TextEncoding::System:
    case TextEncoding::Auto:
        return QString::fromLocal8Bit(payload);
    case TextEncoding::Utf8:
    case TextEncoding::Utf8Bom:
        break;
    }
    return QString::fromUtf8(payload);
}

QByteArray TextDocument::encode(const QString& text, TextEncoding encoding)
{
    switch (encoding) {
    case TextEncoding::Utf8Bom:
        return kUtf8Bom + text.toUtf8();
    case TextEncoding::Utf16LE:
        return kUtf16LeBom + encodeUtf16(text, true);
    case TextEncoding::Utf16BE:
        return kUtf16BeBom + encodeUtf16(text, false);
    case TextEncoding::Utf32LE:
        return kUtf32LeBom + encodeUtf32(text, true);
    case TextEncoding::Utf32BE:
        return kUtf32BeBom + encodeUtf32(text, false);
    case TextEncoding::Latin1:
        return text.toLatin1();
    case TextEncoding::Gb18030: {
        QStringEncoder encoder("GB18030");
        return encoder.encode(text);
    }
    case TextEncoding::System:
    case TextEncoding::Auto:
        return text.toLocal8Bit();
    case TextEncoding::Utf8:
        break;
    }
    return text.toUtf8();
}

} // namespace qwm
