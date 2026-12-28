// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>

namespace qwm {

// 从 Office 文档（.docx/.docm/.xlsx/.xlsm/.pptx 以及旧版二进制 .doc/.xls/.ppt）和
// PDF 文档（.pdf）中提取纯文字内容用于比较：仅保留正文段落文字 / 单元格文本 /
// PDF 页面文字，不包含格式、样式、图片等。
class OfficeTextExtractor
{
public:
    static bool isOfficeFile(const QString& path);
    static bool extract(const QString& path, QString* text, QString* error = nullptr);
};

} // namespace qwm
