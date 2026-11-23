// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "SyntaxManager.h"

#include <QFileInfo>
#include <QHash>
#include <QSet>

namespace qwm {

namespace {

struct LanguageSpec {
    QSet<QString> keywords;
    QSet<QString> types;
    QStringList lineComments;
    QString blockStart;
    QString blockEnd;
    QString quotes;
    bool hashPreprocessor = false;
    bool keywordsCaseInsensitive = false;
};

QSet<QString> toSet(const QStringList& list, bool lower = false)
{
    QSet<QString> set;
    for (QString item : list) {
        if (lower)
            item = item.toLower();
        set.insert(item);
    }
    return set;
}

LanguageSpec makeCpp()
{
    LanguageSpec spec;
    spec.keywords = toSet({
        QStringLiteral("alignas"), QStringLiteral("alignof"), QStringLiteral("asm"),
        QStringLiteral("auto"), QStringLiteral("bool"), QStringLiteral("break"),
        QStringLiteral("case"), QStringLiteral("catch"), QStringLiteral("char"),
        QStringLiteral("char16_t"), QStringLiteral("char32_t"), QStringLiteral("class"),
        QStringLiteral("concept"), QStringLiteral("const"), QStringLiteral("consteval"),
        QStringLiteral("constexpr"), QStringLiteral("constinit"), QStringLiteral("const_cast"),
        QStringLiteral("continue"), QStringLiteral("co_await"), QStringLiteral("co_return"),
        QStringLiteral("co_yield"), QStringLiteral("decltype"), QStringLiteral("default"),
        QStringLiteral("delete"), QStringLiteral("do"), QStringLiteral("double"),
        QStringLiteral("dynamic_cast"), QStringLiteral("else"), QStringLiteral("enum"),
        QStringLiteral("explicit"), QStringLiteral("export"), QStringLiteral("extern"),
        QStringLiteral("false"), QStringLiteral("final"), QStringLiteral("float"),
        QStringLiteral("for"), QStringLiteral("friend"), QStringLiteral("goto"),
        QStringLiteral("if"), QStringLiteral("inline"), QStringLiteral("int"),
        QStringLiteral("long"), QStringLiteral("mutable"), QStringLiteral("namespace"),
        QStringLiteral("new"), QStringLiteral("noexcept"), QStringLiteral("nullptr"),
        QStringLiteral("operator"), QStringLiteral("override"), QStringLiteral("private"),
        QStringLiteral("protected"), QStringLiteral("public"), QStringLiteral("register"),
        QStringLiteral("reinterpret_cast"), QStringLiteral("requires"), QStringLiteral("return"),
        QStringLiteral("short"), QStringLiteral("signed"), QStringLiteral("sizeof"),
        QStringLiteral("static"), QStringLiteral("static_assert"), QStringLiteral("static_cast"),
        QStringLiteral("struct"), QStringLiteral("switch"), QStringLiteral("template"),
        QStringLiteral("this"), QStringLiteral("throw"), QStringLiteral("true"),
        QStringLiteral("try"), QStringLiteral("typedef"), QStringLiteral("typeid"),
        QStringLiteral("typename"), QStringLiteral("union"), QStringLiteral("unsigned"),
        QStringLiteral("using"), QStringLiteral("virtual"), QStringLiteral("void"),
        QStringLiteral("volatile"), QStringLiteral("wchar_t"), QStringLiteral("while")
    });
    spec.types = toSet({
        QStringLiteral("QString"), QStringLiteral("QStringList"), QStringLiteral("QVector"),
        QStringLiteral("QList"), QStringLiteral("QMap"), QStringLiteral("QHash"),
        QStringLiteral("QSet"), QStringLiteral("QByteArray"), QStringLiteral("QFile"),
        QStringLiteral("QFileInfo"), QStringLiteral("QDir"), QStringLiteral("QWidget"),
        QStringLiteral("QObject"), QStringLiteral("size_t"), QStringLiteral("int8_t"),
        QStringLiteral("uint8_t"), QStringLiteral("int16_t"), QStringLiteral("uint16_t"),
        QStringLiteral("int32_t"), QStringLiteral("uint32_t"), QStringLiteral("int64_t"),
        QStringLiteral("uint64_t"), QStringLiteral("std")
    });
    spec.lineComments = {QStringLiteral("//")};
    spec.blockStart = QStringLiteral("/*");
    spec.blockEnd = QStringLiteral("*/");
    spec.quotes = QStringLiteral("\"'");
    spec.hashPreprocessor = true;
    return spec;
}

LanguageSpec makeJavaScript()
{
    LanguageSpec spec;
    spec.keywords = toSet({
        QStringLiteral("async"), QStringLiteral("await"), QStringLiteral("break"),
        QStringLiteral("case"), QStringLiteral("catch"), QStringLiteral("class"),
        QStringLiteral("const"), QStringLiteral("continue"), QStringLiteral("debugger"),
        QStringLiteral("default"), QStringLiteral("delete"), QStringLiteral("do"),
        QStringLiteral("else"), QStringLiteral("export"), QStringLiteral("extends"),
        QStringLiteral("finally"), QStringLiteral("for"), QStringLiteral("from"),
        QStringLiteral("function"), QStringLiteral("get"), QStringLiteral("if"),
        QStringLiteral("import"), QStringLiteral("in"), QStringLiteral("instanceof"),
        QStringLiteral("let"), QStringLiteral("new"), QStringLiteral("of"),
        QStringLiteral("return"), QStringLiteral("set"), QStringLiteral("static"),
        QStringLiteral("super"), QStringLiteral("switch"), QStringLiteral("this"),
        QStringLiteral("throw"), QStringLiteral("try"), QStringLiteral("typeof"),
        QStringLiteral("var"), QStringLiteral("void"), QStringLiteral("while"),
        QStringLiteral("with"), QStringLiteral("yield"), QStringLiteral("true"),
        QStringLiteral("false"), QStringLiteral("null"), QStringLiteral("undefined"),
        QStringLiteral("interface"), QStringLiteral("type"), QStringLiteral("implements"),
        QStringLiteral("public"), QStringLiteral("private"), QStringLiteral("protected"),
        QStringLiteral("readonly"), QStringLiteral("enum"), QStringLiteral("namespace"),
        QStringLiteral("declare"), QStringLiteral("as")
    });
    spec.lineComments = {QStringLiteral("//")};
    spec.blockStart = QStringLiteral("/*");
    spec.blockEnd = QStringLiteral("*/");
    spec.quotes = QStringLiteral("\"'`");
    return spec;
}

LanguageSpec makePython()
{
    LanguageSpec spec;
    spec.keywords = toSet({
        QStringLiteral("and"), QStringLiteral("as"), QStringLiteral("assert"),
        QStringLiteral("async"), QStringLiteral("await"), QStringLiteral("break"),
        QStringLiteral("class"), QStringLiteral("continue"), QStringLiteral("def"),
        QStringLiteral("del"), QStringLiteral("elif"), QStringLiteral("else"),
        QStringLiteral("except"), QStringLiteral("False"), QStringLiteral("finally"),
        QStringLiteral("for"), QStringLiteral("from"), QStringLiteral("global"),
        QStringLiteral("if"), QStringLiteral("import"), QStringLiteral("in"),
        QStringLiteral("is"), QStringLiteral("lambda"), QStringLiteral("None"),
        QStringLiteral("nonlocal"), QStringLiteral("not"), QStringLiteral("or"),
        QStringLiteral("pass"), QStringLiteral("raise"), QStringLiteral("return"),
        QStringLiteral("True"), QStringLiteral("try"), QStringLiteral("while"),
        QStringLiteral("with"), QStringLiteral("yield"), QStringLiteral("self")
    });
    spec.lineComments = {QStringLiteral("#")};
    spec.quotes = QStringLiteral("\"'");
    return spec;
}

LanguageSpec makeShell()
{
    LanguageSpec spec;
    spec.keywords = toSet({
        QStringLiteral("if"), QStringLiteral("then"), QStringLiteral("else"),
        QStringLiteral("elif"), QStringLiteral("fi"), QStringLiteral("for"),
        QStringLiteral("while"), QStringLiteral("until"), QStringLiteral("do"),
        QStringLiteral("done"), QStringLiteral("case"), QStringLiteral("esac"),
        QStringLiteral("function"), QStringLiteral("return"), QStringLiteral("local"),
        QStringLiteral("export"), QStringLiteral("readonly"), QStringLiteral("unset"),
        QStringLiteral("echo"), QStringLiteral("cd"), QStringLiteral("exit"),
        QStringLiteral("set"), QStringLiteral("source"), QStringLiteral("alias"),
        QStringLiteral("break"), QStringLiteral("continue"), QStringLiteral("in")
    });
    spec.lineComments = {QStringLiteral("#")};
    spec.quotes = QStringLiteral("\"'`");
    return spec;
}

LanguageSpec makeSql()
{
    LanguageSpec spec;
    spec.keywords = toSet({
        QStringLiteral("select"), QStringLiteral("from"), QStringLiteral("where"),
        QStringLiteral("insert"), QStringLiteral("into"), QStringLiteral("values"),
        QStringLiteral("update"), QStringLiteral("set"), QStringLiteral("delete"),
        QStringLiteral("create"), QStringLiteral("table"), QStringLiteral("index"),
        QStringLiteral("view"), QStringLiteral("join"), QStringLiteral("left"),
        QStringLiteral("right"), QStringLiteral("inner"), QStringLiteral("outer"),
        QStringLiteral("on"), QStringLiteral("group"), QStringLiteral("by"),
        QStringLiteral("order"), QStringLiteral("having"), QStringLiteral("limit"),
        QStringLiteral("offset"), QStringLiteral("as"), QStringLiteral("and"),
        QStringLiteral("or"), QStringLiteral("not"), QStringLiteral("null"),
        QStringLiteral("is"), QStringLiteral("in"), QStringLiteral("like"),
        QStringLiteral("between"), QStringLiteral("distinct"), QStringLiteral("union"),
        QStringLiteral("all"), QStringLiteral("case"), QStringLiteral("when"),
        QStringLiteral("then"), QStringLiteral("else"), QStringLiteral("end"),
        QStringLiteral("primary"), QStringLiteral("key"), QStringLiteral("foreign"),
        QStringLiteral("references"), QStringLiteral("drop"), QStringLiteral("alter"),
        QStringLiteral("add"), QStringLiteral("column"), QStringLiteral("default"),
        QStringLiteral("constraint"), QStringLiteral("varchar"), QStringLiteral("int"),
        QStringLiteral("integer"), QStringLiteral("text"), QStringLiteral("date"),
        QStringLiteral("timestamp"), QStringLiteral("boolean"), QStringLiteral("auto_increment")
    }, true);
    spec.types = toSet({
        QStringLiteral("varchar"), QStringLiteral("int"), QStringLiteral("integer"),
        QStringLiteral("text"), QStringLiteral("date"), QStringLiteral("timestamp"),
        QStringLiteral("boolean"), QStringLiteral("decimal"), QStringLiteral("numeric")
    }, true);
    spec.lineComments = {QStringLiteral("--")};
    spec.blockStart = QStringLiteral("/*");
    spec.blockEnd = QStringLiteral("*/");
    spec.quotes = QStringLiteral("'\"");
    spec.keywordsCaseInsensitive = true;
    return spec;
}

LanguageSpec makePascal()
{
    LanguageSpec spec;
    spec.keywords = toSet({
        QStringLiteral("begin"), QStringLiteral("end"), QStringLiteral("program"),
        QStringLiteral("unit"), QStringLiteral("interface"), QStringLiteral("implementation"),
        QStringLiteral("uses"), QStringLiteral("type"), QStringLiteral("var"),
        QStringLiteral("const"), QStringLiteral("procedure"), QStringLiteral("function"),
        QStringLiteral("class"), QStringLiteral("record"), QStringLiteral("array"),
        QStringLiteral("of"), QStringLiteral("if"), QStringLiteral("then"),
        QStringLiteral("else"), QStringLiteral("while"), QStringLiteral("do"),
        QStringLiteral("for"), QStringLiteral("to"), QStringLiteral("downto"),
        QStringLiteral("repeat"), QStringLiteral("until"), QStringLiteral("case"),
        QStringLiteral("with"), QStringLiteral("try"), QStringLiteral("except"),
        QStringLiteral("finally"), QStringLiteral("raise"), QStringLiteral("inherited"),
        QStringLiteral("constructor"), QStringLiteral("destructor"), QStringLiteral("property"),
        QStringLiteral("private"), QStringLiteral("protected"), QStringLiteral("public"),
        QStringLiteral("published"), QStringLiteral("virtual"), QStringLiteral("override"),
        QStringLiteral("object"), QStringLiteral("nil"), QStringLiteral("true"),
        QStringLiteral("false"), QStringLiteral("string"), QStringLiteral("integer")
    }, true);
    spec.lineComments = {QStringLiteral("//")};
    spec.blockStart = QStringLiteral("{");
    spec.blockEnd = QStringLiteral("}");
    spec.quotes = QStringLiteral("'");
    spec.keywordsCaseInsensitive = true;
    return spec;
}

LanguageSpec makeBatch()
{
    LanguageSpec spec;
    spec.keywords = toSet({
        QStringLiteral("if"), QStringLiteral("else"), QStringLiteral("for"),
        QStringLiteral("in"), QStringLiteral("do"), QStringLiteral("goto"),
        QStringLiteral("call"), QStringLiteral("exit"), QStringLiteral("set"),
        QStringLiteral("setlocal"), QStringLiteral("endlocal"), QStringLiteral("shift"),
        QStringLiteral("pause"), QStringLiteral("rem"), QStringLiteral("exist"),
        QStringLiteral("errorlevel"), QStringLiteral("not"), QStringLiteral("defined")
    }, true);
    spec.lineComments = {QStringLiteral("::"), QStringLiteral("rem ")};
    spec.quotes = QStringLiteral("\"");
    spec.keywordsCaseInsensitive = true;
    return spec;
}

LanguageSpec makeMakefile()
{
    LanguageSpec spec;
    spec.keywords = toSet({
        QStringLiteral("include"), QStringLiteral("ifeq"), QStringLiteral("ifneq"),
        QStringLiteral("ifdef"), QStringLiteral("ifndef"), QStringLiteral("else"),
        QStringLiteral("endif"), QStringLiteral("define"), QStringLiteral("endef"),
        QStringLiteral("export"), QStringLiteral("override"), QStringLiteral("unexport")
    });
    spec.lineComments = {QStringLiteral("#")};
    spec.quotes = QStringLiteral("\"'");
    return spec;
}

LanguageSpec makeIni()
{
    LanguageSpec spec;
    spec.lineComments = {QStringLiteral("#"), QStringLiteral(";")};
    spec.quotes = QStringLiteral("\"'");
    return spec;
}

LanguageSpec makeCMake()
{
    LanguageSpec spec;
    spec.keywords = toSet({
        QStringLiteral("cmake_minimum_required"), QStringLiteral("project"), QStringLiteral("set"),
        QStringLiteral("unset"), QStringLiteral("message"), QStringLiteral("add_executable"),
        QStringLiteral("add_library"), QStringLiteral("target_link_libraries"),
        QStringLiteral("target_include_directories"), QStringLiteral("target_compile_features"),
        QStringLiteral("target_compile_definitions"), QStringLiteral("target_compile_options"),
        QStringLiteral("set_target_properties"), QStringLiteral("add_subdirectory"),
        QStringLiteral("include"), QStringLiteral("find_package"), QStringLiteral("install"),
        QStringLiteral("option"), QStringLiteral("if"), QStringLiteral("elseif"),
        QStringLiteral("else"), QStringLiteral("endif"), QStringLiteral("foreach"),
        QStringLiteral("endforeach"), QStringLiteral("while"), QStringLiteral("endwhile"),
        QStringLiteral("function"), QStringLiteral("endfunction"), QStringLiteral("macro"),
        QStringLiteral("endmacro"), QStringLiteral("return"), QStringLiteral("list"),
        QStringLiteral("string"), QStringLiteral("file"), QStringLiteral("get_filename_component"),
        QStringLiteral("configure_file"), QStringLiteral("add_custom_command"),
        QStringLiteral("add_custom_target"), QStringLiteral("include_directories"),
        QStringLiteral("link_directories"), QStringLiteral("file")
    }, true);
    spec.lineComments = {QStringLiteral("#")};
    spec.quotes = QStringLiteral("\"");
    return spec;
}

LanguageSpec makeCss()
{
    LanguageSpec spec;
    spec.blockStart = QStringLiteral("/*");
    spec.blockEnd = QStringLiteral("*/");
    spec.quotes = QStringLiteral("\"'");
    return spec;
}

LanguageSpec makeJson()
{
    LanguageSpec spec;
    spec.quotes = QStringLiteral("\"");
    return spec;
}

LanguageSpec makeJavaCSharp(bool csharp)
{
    LanguageSpec spec;
    QStringList words = {
        QStringLiteral("abstract"), QStringLiteral("as"), QStringLiteral("async"),
        QStringLiteral("await"), QStringLiteral("base"), QStringLiteral("bool"),
        QStringLiteral("break"), QStringLiteral("byte"), QStringLiteral("case"),
        QStringLiteral("catch"), QStringLiteral("char"), QStringLiteral("class"),
        QStringLiteral("const"), QStringLiteral("continue"), QStringLiteral("decimal"),
        QStringLiteral("default"), QStringLiteral("delegate"), QStringLiteral("delete"),
        QStringLiteral("do"), QStringLiteral("double"), QStringLiteral("else"),
        QStringLiteral("enum"), QStringLiteral("event"), QStringLiteral("explicit"),
        QStringLiteral("extern"), QStringLiteral("false"), QStringLiteral("final"),
        QStringLiteral("finally"), QStringLiteral("fixed"), QStringLiteral("float"),
        QStringLiteral("for"), QStringLiteral("foreach"), QStringLiteral("get"),
        QStringLiteral("goto"), QStringLiteral("if"), QStringLiteral("implements"),
        QStringLiteral("implicit"), QStringLiteral("import"), QStringLiteral("in"),
        QStringLiteral("int"), QStringLiteral("interface"), QStringLiteral("internal"),
        QStringLiteral("is"), QStringLiteral("lock"), QStringLiteral("long"),
        QStringLiteral("namespace"), QStringLiteral("new"), QStringLiteral("null"),
        QStringLiteral("object"), QStringLiteral("operator"), QStringLiteral("out"),
        QStringLiteral("override"), QStringLiteral("package"), QStringLiteral("params"),
        QStringLiteral("private"), QStringLiteral("protected"), QStringLiteral("public"),
        QStringLiteral("readonly"), QStringLiteral("ref"), QStringLiteral("return"),
        QStringLiteral("sealed"), QStringLiteral("set"), QStringLiteral("short"),
        QStringLiteral("sizeof"), QStringLiteral("stackalloc"), QStringLiteral("static"),
        QStringLiteral("string"), QStringLiteral("struct"), QStringLiteral("super"),
        QStringLiteral("switch"), QStringLiteral("this"), QStringLiteral("throw"),
        QStringLiteral("true"), QStringLiteral("try"), QStringLiteral("typeof"),
        QStringLiteral("uint"), QStringLiteral("ulong"), QStringLiteral("unsafe"),
        QStringLiteral("ushort"), QStringLiteral("using"), QStringLiteral("var"),
        QStringLiteral("virtual"), QStringLiteral("void"), QStringLiteral("volatile"),
        QStringLiteral("while"), QStringLiteral("yield"), QStringLiteral("extends"),
        QStringLiteral("throws"), QStringLiteral("synchronized"), QStringLiteral("instanceof"),
        QStringLiteral("native"), QStringLiteral("transient")
    };
    Q_UNUSED(csharp);
    spec.keywords = toSet(words);
    spec.lineComments = {QStringLiteral("//")};
    spec.blockStart = QStringLiteral("/*");
    spec.blockEnd = QStringLiteral("*/");
    spec.quotes = QStringLiteral("\"'");
    return spec;
}

const QHash<SyntaxLanguage, LanguageSpec>& languageSpecs()
{
    static const QHash<SyntaxLanguage, LanguageSpec> specs = []() {
        QHash<SyntaxLanguage, LanguageSpec> map;
        map.insert(SyntaxLanguage::Cpp, makeCpp());
        map.insert(SyntaxLanguage::CSharp, makeJavaCSharp(true));
        map.insert(SyntaxLanguage::Java, makeJavaCSharp(false));
        map.insert(SyntaxLanguage::JavaScript, makeJavaScript());
        map.insert(SyntaxLanguage::TypeScript, makeJavaScript());
        map.insert(SyntaxLanguage::Python, makePython());
        map.insert(SyntaxLanguage::Shell, makeShell());
        map.insert(SyntaxLanguage::Css, makeCss());
        map.insert(SyntaxLanguage::Json, makeJson());
        map.insert(SyntaxLanguage::Sql, makeSql());
        map.insert(SyntaxLanguage::Pascal, makePascal());
        map.insert(SyntaxLanguage::Batch, makeBatch());
        map.insert(SyntaxLanguage::Makefile, makeMakefile());
        map.insert(SyntaxLanguage::Ini, makeIni());
        map.insert(SyntaxLanguage::CMake, makeCMake());
        map.insert(SyntaxLanguage::Html, makeJavaScript());
        map.insert(SyntaxLanguage::Xml, makeJavaScript());
        return map;
    }();
    return specs;
}

bool isIdentifierStart(QChar c)
{
    return c.isLetter() || c == QLatin1Char('_') || c == QLatin1Char('$');
}

bool isIdentifierChar(QChar c)
{
    return c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('$');
}

QVector<SyntaxSpan> tokenizeCode(const QString& line, SyntaxLanguage language,
                                 const LanguageSpec& spec, SyntaxState& state)
{
    QVector<SyntaxSpan> spans;
    const int n = line.size();
    int i = 0;

    const QString blockEnd = state.blockEnd.isEmpty() ? spec.blockEnd : state.blockEnd;

    if (state.inBlockComment) {
        const int end = blockEnd.isEmpty() ? -1 : line.indexOf(blockEnd);
        if (end < 0) {
            if (n > 0)
                spans.append({0, n, SyntaxStyle::Comment});
            return spans;
        }
        spans.append({0, static_cast<int>(end + blockEnd.size()), SyntaxStyle::Comment});
        state.inBlockComment = false;
        state.blockEnd.clear();
        i = end + blockEnd.size();
    }

    if (!state.multilineStringEnd.isEmpty()) {
        const int end = line.indexOf(state.multilineStringEnd);
        if (end < 0) {
            if (n > 0)
                spans.append({0, n, SyntaxStyle::String});
            return spans;
        }
        spans.append({0, static_cast<int>(end + state.multilineStringEnd.size()),
                      SyntaxStyle::String});
        i = end + state.multilineStringEnd.size();
        state.multilineStringEnd.clear();
    }

    while (i < n) {
        // 行注释
        bool commentFound = false;
        for (const QString& token : spec.lineComments) {
            if (i + token.size() > n)
                continue;
            const Qt::CaseSensitivity cs = spec.keywordsCaseInsensitive
                ? Qt::CaseInsensitive : Qt::CaseSensitive;
            if (line.mid(i, token.size()).compare(token, cs) != 0)
                continue;
            if (language == SyntaxLanguage::Shell && token == QStringLiteral("#")
                && i > 0 && !line.at(i - 1).isSpace()) {
                continue;
            }
            spans.append({i, n - i, SyntaxStyle::Comment});
            commentFound = true;
            break;
        }
        if (commentFound)
            return spans;

        // Python 三引号字符串
        if (language == SyntaxLanguage::Python
            && (line.mid(i, 3) == QStringLiteral("'''") || line.mid(i, 3) == QStringLiteral("\"\"\""))) {
            const QString delim = line.mid(i, 3);
            const int end = line.indexOf(delim, i + 3);
            if (end < 0) {
                spans.append({i, n - i, SyntaxStyle::String});
                state.multilineStringEnd = delim;
                return spans;
            }
            spans.append({i, end + 3 - i, SyntaxStyle::String});
            i = end + 3;
            continue;
        }

        // 块注释
        if (!spec.blockStart.isEmpty() && line.mid(i, spec.blockStart.size()) == spec.blockStart) {
            const int end = line.indexOf(spec.blockEnd, i + spec.blockStart.size());
            if (end < 0) {
                spans.append({i, n - i, SyntaxStyle::Comment});
                state.inBlockComment = true;
                state.blockEnd = spec.blockEnd;
                return spans;
            }
            spans.append({i, static_cast<int>(end + spec.blockEnd.size() - i),
                          SyntaxStyle::Comment});
            i = end + spec.blockEnd.size();
            continue;
        }

        const QChar c = line.at(i);

        // 预处理指令
        if (spec.hashPreprocessor && c == QLatin1Char('#')) {
            bool onlySpaceBefore = true;
            for (int k = 0; k < i; ++k) {
                if (!line.at(k).isSpace()) {
                    onlySpaceBefore = false;
                    break;
                }
            }
            if (onlySpaceBefore) {
                spans.append({i, n - i, SyntaxStyle::Preprocessor});
                return spans;
            }
        }

        // 字符串
        if (spec.quotes.contains(c)) {
            const QChar quote = c;
            int j = i + 1;
            while (j < n) {
                if (line.at(j) == QLatin1Char('\\')) {
                    j += 2;
                    continue;
                }
                if (line.at(j) == quote) {
                    ++j;
                    break;
                }
                ++j;
            }
            j = qMin(j, n);
            spans.append({i, j - i, SyntaxStyle::String});
            i = j;
            continue;
        }

        // 数字
        if (c.isDigit()) {
            int j = i;
            if (c == QLatin1Char('0') && i + 1 < n
                && (line.at(i + 1) == QLatin1Char('x') || line.at(i + 1) == QLatin1Char('X'))) {
                j = i + 2;
                while (j < n && (line.at(j).isDigit()
                                 || (line.at(j).toLower() >= QLatin1Char('a')
                                     && line.at(j).toLower() <= QLatin1Char('f')))) {
                    ++j;
                }
            } else {
                while (j < n && (line.at(j).isDigit() || line.at(j) == QLatin1Char('.')))
                    ++j;
                if (j < n && (line.at(j) == QLatin1Char('e') || line.at(j) == QLatin1Char('E'))) {
                    ++j;
                    if (j < n && (line.at(j) == QLatin1Char('+') || line.at(j) == QLatin1Char('-')))
                        ++j;
                    while (j < n && line.at(j).isDigit())
                        ++j;
                }
            }
            spans.append({i, j - i, SyntaxStyle::Number});
            i = j;
            continue;
        }

        // 标识符 / 关键字
        if (isIdentifierStart(c)) {
            int j = i + 1;
            while (j < n && isIdentifierChar(line.at(j)))
                ++j;
            QString word = line.mid(i, j - i);
            QString lookup = word;
            if (spec.keywordsCaseInsensitive)
                lookup = lookup.toLower();

            // QSet 没有带大小写敏感参数的 contains()；关键字/类型集合在
            // 大小写不敏感的语言中已全部存为小写，因此只需查 lookup。
            if (spec.types.contains(lookup) || spec.types.contains(word))
                spans.append({i, j - i, SyntaxStyle::Type});
            else if (spec.keywords.contains(lookup) || spec.keywords.contains(word))
                spans.append({i, j - i, SyntaxStyle::Keyword});
            i = j;
            continue;
        }

        // 运算符
        if (QStringLiteral("+-*/%=<>!&|^~?:.").contains(c)) {
            int j = i + 1;
            while (j < n && QStringLiteral("+-*/%=<>!&|^~?:").contains(line.at(j)))
                ++j;
            spans.append({i, j - i, SyntaxStyle::Operator});
            i = j;
            continue;
        }

        ++i;
    }

    return spans;
}

QVector<SyntaxSpan> tokenizeMarkup(const QString& line, bool html, SyntaxState& state)
{
    QVector<SyntaxSpan> spans;
    const int n = line.size();
    int i = 0;

    if (state.inBlockComment) {
        const int end = line.indexOf(QStringLiteral("-->"));
        if (end < 0) {
            if (n > 0)
                spans.append({0, n, SyntaxStyle::Comment});
            return spans;
        }
        spans.append({0, end + 3, SyntaxStyle::Comment});
        state.inBlockComment = false;
        state.blockEnd.clear();
        i = end + 3;
    }

    while (i < n) {
        if (line.mid(i, 4) == QStringLiteral("<!--")) {
            const int end = line.indexOf(QStringLiteral("-->"), i + 4);
            if (end < 0) {
                spans.append({i, n - i, SyntaxStyle::Comment});
                state.inBlockComment = true;
                state.blockEnd = QStringLiteral("-->");
                return spans;
            }
            spans.append({i, end + 3 - i, SyntaxStyle::Comment});
            i = end + 3;
            continue;
        }
        if (html && line.mid(i, 9).compare(QStringLiteral("<![CDATA["), Qt::CaseInsensitive) == 0) {
            const int end = line.indexOf(QStringLiteral("]]>"), i + 9);
            const int stop = end < 0 ? n : end + 3;
            spans.append({i, stop - i, SyntaxStyle::Comment});
            i = stop;
            continue;
        }

        if (line.at(i) == QLatin1Char('<')) {
            int end = i + 1;
            QChar quote;
            while (end < n) {
                const QChar ch = line.at(end);
                if (!quote.isNull()) {
                    if (ch == quote)
                        quote = QChar();
                } else if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
                    quote = ch;
                } else if (ch == QLatin1Char('>')) {
                    break;
                }
                ++end;
            }
            if (end >= n)
                end = n - 1;

            int p = i + 1;
            if (p < n && line.at(p) == QLatin1Char('/')) {
                spans.append({i, 2, SyntaxStyle::Tag});
                p = i + 2;
            } else {
                spans.append({i, 1, SyntaxStyle::Tag});
            }

            if (p < n && line.at(p) == QLatin1Char('!')) {
                spans.append({p, end + 1 - p, SyntaxStyle::Tag});
                i = end + 1;
                continue;
            }

            const int nameStart = p;
            while (p < end && (line.at(p).isLetterOrNumber()
                               || line.at(p) == QLatin1Char('-')
                               || line.at(p) == QLatin1Char('_')
                               || line.at(p) == QLatin1Char(':'))) {
                ++p;
            }
            if (p > nameStart)
                spans.append({nameStart, p - nameStart, SyntaxStyle::Keyword});

            while (p < end) {
                const QChar ch = line.at(p);
                if (ch.isSpace() || ch == QLatin1Char('/')) {
                    ++p;
                    continue;
                }
                if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
                    const QChar q = ch;
                    int j = p + 1;
                    while (j < end && line.at(j) != q)
                        ++j;
                    if (j < end)
                        ++j;
                    spans.append({p, qMin(j, n) - p, SyntaxStyle::String});
                    p = qMin(j, n);
                    continue;
                }
                if (ch == QLatin1Char('=')) {
                    spans.append({p, 1, SyntaxStyle::Operator});
                    ++p;
                    continue;
                }
                if (ch.isLetter() || ch == QLatin1Char('_') || ch == QLatin1Char(':')) {
                    int j = p;
                    while (j < end && (line.at(j).isLetterOrNumber()
                                       || line.at(j) == QLatin1Char('-')
                                       || line.at(j) == QLatin1Char('_')
                                       || line.at(j) == QLatin1Char(':'))) {
                        ++j;
                    }
                    spans.append({p, j - p, SyntaxStyle::Attribute});
                    p = j;
                    continue;
                }
                ++p;
            }

            if (end < n)
                spans.append({end, 1, SyntaxStyle::Tag});
            i = end + 1;
            continue;
        }

        ++i;
    }

    return spans;
}

} // namespace

SyntaxLanguage SyntaxManager::languageForFile(const QString& pathOrName)
{
    const QFileInfo info(pathOrName);
    const QString name = info.fileName().toLower();
    const QString suffix = info.suffix().toLower();

    if (name == QStringLiteral("cmakelists.txt") || suffix == QStringLiteral("cmake"))
        return SyntaxLanguage::CMake;
    if (name == QStringLiteral("makefile") || name == QStringLiteral("gnumakefile")
        || suffix == QStringLiteral("mk") || suffix == QStringLiteral("make"))
        return SyntaxLanguage::Makefile;
    if (suffix == QStringLiteral("pro") || suffix == QStringLiteral("pri"))
        return SyntaxLanguage::Shell;

    static const QHash<QString, SyntaxLanguage> map = []() {
        QHash<QString, SyntaxLanguage> m;
        const QStringList cpp = {QStringLiteral("c"), QStringLiteral("h"), QStringLiteral("hpp"),
                                 QStringLiteral("hh"), QStringLiteral("hxx"), QStringLiteral("cc"),
                                 QStringLiteral("cpp"), QStringLiteral("cxx"), QStringLiteral("inl"),
                                 QStringLiteral("ipp")};
        for (const QString& ext : cpp)
            m.insert(ext, SyntaxLanguage::Cpp);
        m.insert(QStringLiteral("cs"), SyntaxLanguage::CSharp);
        m.insert(QStringLiteral("java"), SyntaxLanguage::Java);
        const QStringList js = {QStringLiteral("js"), QStringLiteral("mjs"), QStringLiteral("cjs"),
                                QStringLiteral("jsx")};
        for (const QString& ext : js)
            m.insert(ext, SyntaxLanguage::JavaScript);
        m.insert(QStringLiteral("ts"), SyntaxLanguage::TypeScript);
        m.insert(QStringLiteral("tsx"), SyntaxLanguage::TypeScript);
        m.insert(QStringLiteral("py"), SyntaxLanguage::Python);
        m.insert(QStringLiteral("pyw"), SyntaxLanguage::Python);
        m.insert(QStringLiteral("sh"), SyntaxLanguage::Shell);
        m.insert(QStringLiteral("bash"), SyntaxLanguage::Shell);
        m.insert(QStringLiteral("zsh"), SyntaxLanguage::Shell);
        const QStringList xml = {QStringLiteral("xml"), QStringLiteral("xsd"), QStringLiteral("xsl"),
                                 QStringLiteral("svg"), QStringLiteral("ui"), QStringLiteral("qrc"),
                                 QStringLiteral("qss"), QStringLiteral("plist")};
        for (const QString& ext : xml)
            m.insert(ext, SyntaxLanguage::Xml);
        m.insert(QStringLiteral("html"), SyntaxLanguage::Html);
        m.insert(QStringLiteral("htm"), SyntaxLanguage::Html);
        m.insert(QStringLiteral("xhtml"), SyntaxLanguage::Html);
        m.insert(QStringLiteral("css"), SyntaxLanguage::Css);
        m.insert(QStringLiteral("scss"), SyntaxLanguage::Css);
        m.insert(QStringLiteral("less"), SyntaxLanguage::Css);
        m.insert(QStringLiteral("json"), SyntaxLanguage::Json);
        m.insert(QStringLiteral("sql"), SyntaxLanguage::Sql);
        m.insert(QStringLiteral("pas"), SyntaxLanguage::Pascal);
        m.insert(QStringLiteral("pp"), SyntaxLanguage::Pascal);
        m.insert(QStringLiteral("dpr"), SyntaxLanguage::Pascal);
        m.insert(QStringLiteral("bat"), SyntaxLanguage::Batch);
        m.insert(QStringLiteral("cmd"), SyntaxLanguage::Batch);
        m.insert(QStringLiteral("ini"), SyntaxLanguage::Ini);
        m.insert(QStringLiteral("cfg"), SyntaxLanguage::Ini);
        m.insert(QStringLiteral("conf"), SyntaxLanguage::Ini);
        m.insert(QStringLiteral("desktop"), SyntaxLanguage::Ini);
        m.insert(QStringLiteral("editorconfig"), SyntaxLanguage::Ini);
        return m;
    }();

    return map.value(suffix, SyntaxLanguage::PlainText);
}

QString SyntaxManager::languageName(SyntaxLanguage language)
{
    switch (language) {
    case SyntaxLanguage::Cpp:        return QStringLiteral("C/C++");
    case SyntaxLanguage::CSharp:     return QStringLiteral("C#");
    case SyntaxLanguage::Java:       return QStringLiteral("Java");
    case SyntaxLanguage::JavaScript: return QStringLiteral("JavaScript");
    case SyntaxLanguage::TypeScript: return QStringLiteral("TypeScript");
    case SyntaxLanguage::Python:     return QStringLiteral("Python");
    case SyntaxLanguage::Shell:      return QStringLiteral("Shell");
    case SyntaxLanguage::Html:       return QStringLiteral("HTML");
    case SyntaxLanguage::Xml:        return QStringLiteral("XML");
    case SyntaxLanguage::Css:        return QStringLiteral("CSS");
    case SyntaxLanguage::Json:       return QStringLiteral("JSON");
    case SyntaxLanguage::Sql:        return QStringLiteral("SQL");
    case SyntaxLanguage::Pascal:     return QStringLiteral("Pascal");
    case SyntaxLanguage::Batch:      return QStringLiteral("Batch");
    case SyntaxLanguage::Makefile:   return QStringLiteral("Makefile");
    case SyntaxLanguage::Ini:        return QStringLiteral("INI");
    case SyntaxLanguage::CMake:      return QStringLiteral("CMake");
    case SyntaxLanguage::PlainText:  break;
    }
    return QStringLiteral("Plain Text");
}

QStringList SyntaxManager::supportedExtensions()
{
    return QStringList{
        QStringLiteral("c"), QStringLiteral("cpp"), QStringLiteral("h"), QStringLiteral("hpp"),
        QStringLiteral("cs"), QStringLiteral("java"), QStringLiteral("js"), QStringLiteral("ts"),
        QStringLiteral("py"), QStringLiteral("sh"), QStringLiteral("html"), QStringLiteral("xml"),
        QStringLiteral("css"), QStringLiteral("json"), QStringLiteral("sql"), QStringLiteral("pas"),
        QStringLiteral("bat"), QStringLiteral("ini"), QStringLiteral("cmake")
    };
}

QVector<SyntaxSpan> SyntaxManager::tokenizeLine(const QString& line,
                                                SyntaxLanguage language,
                                                SyntaxState& state)
{
    if (line.isEmpty())
        return QVector<SyntaxSpan>();

    if (language == SyntaxLanguage::Html || language == SyntaxLanguage::Xml)
        return tokenizeMarkup(line, language == SyntaxLanguage::Html, state);

    if (language == SyntaxLanguage::PlainText)
        return QVector<SyntaxSpan>();

    const auto it = languageSpecs().constFind(language);
    if (it == languageSpecs().constEnd())
        return QVector<SyntaxSpan>();

    return tokenizeCode(line, language, it.value(), state);
}

QStringList SyntaxManager::keywords(SyntaxLanguage language)
{
    const auto it = languageSpecs().constFind(language);
    if (it == languageSpecs().constEnd())
        return QStringList();
    QStringList list = it.value().keywords.values();
    list.sort(Qt::CaseInsensitive);
    return list;
}

} // namespace qwm
