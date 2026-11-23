// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "DiffTypes.h"

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

namespace qwm {

// A text file loaded into memory: raw text, per-line EOL information and
// the detected character encoding.  The class performs no diff work; it is
// the model used by all text based views and by the report/patch writers.
class TextDocument
{
public:
    TextDocument();
    explicit TextDocument(const QString& path);

    bool load(const QString& path, QString* error = nullptr,
              TextEncoding encoding = TextEncoding::Auto);
    bool loadFromText(const QString& text, const QString& displayName = QString());
    bool save(const QString& path, QString* error = nullptr) const;
    bool save(QString* error = nullptr) const;

    bool isValid() const { return m_exists; }
    bool isEmpty() const { return m_lines.isEmpty(); }
    QString path() const { return m_path; }
    void setPath(const QString& path);
    QString fileName() const;
    QString displayName() const;

    const QString& text() const { return m_text; }
    void setText(const QString& text);

    const QVector<TextLine>& lines() const { return m_lines; }
    void setLines(const QVector<TextLine>& lines);
    void setPlainLines(const QStringList& lines);

    QStringList plainLines() const;

    TextEncoding encoding() const { return m_encoding; }
    void setEncoding(TextEncoding encoding) { m_encoding = encoding; }
    bool hasBom() const { return m_hasBom; }

    EolStyle eolStyle() const { return m_eol; }
    void setEolStyle(EolStyle style) { m_eol = style; }

    bool isBinary() const { return m_binary; }
    bool isReadOnly() const;
    qint64 fileSize() const { return m_fileSize; }
    QDateTime fileTime() const;

    bool modified() const { return m_modified; }
    void setModified(bool modified) { m_modified = modified; }

    static QVector<TextLine> splitLines(const QString& text,
                                        EolStyle* eol = nullptr,
                                        bool* mixed = nullptr);
    static QString joinLines(const QVector<TextLine>& lines,
                             const QString& forcedEol = QString());

    static bool looksBinary(const QByteArray& data);
    static TextEncoding detectEncoding(const QByteArray& data, bool* hasBom = nullptr);
    static QString decode(const QByteArray& data, TextEncoding encoding);
    static QByteArray encode(const QString& text, TextEncoding encoding);

private:
    void rebuildFromLines();

    QString m_path;
    QString m_text;
    QVector<TextLine> m_lines;
    TextEncoding m_encoding = TextEncoding::Auto;
    EolStyle m_eol = EolStyle::Unknown;
    bool m_binary = false;
    bool m_modified = false;
    bool m_hasBom = false;
    bool m_exists = false;
    qint64 m_fileSize = -1;
};

} // namespace qwm
