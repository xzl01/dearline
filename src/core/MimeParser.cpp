#include "core/MimeParser.h"

#include "core/TextCodec.h"

#include <QColor>
#include <QFile>
#include <QRegularExpression>
#include <QStringList>
#include <QTextDocument>
#include <QUuid>

namespace Dearline {

namespace {

struct Part {
    QHash<QString, QString> headers;
    QByteArray body;
};

QString fromBytes(const QByteArray &data, const QString &charset)
{
    // GBK / GB18030 / Big5 等中文邮件常见编码走 TextCodec（Qt 没 ICU 时用 iconv）。
    return decodeText(data, charset);
}

QByteArray decodeQuotedPrintableHeaderBytes(const QByteArray &data)
{
    QByteArray out;
    for (int i = 0; i < data.size(); ++i) {
        const char c = data.at(i);
        if (c == '_') {
            out += ' ';
        } else if (c == '=' && i + 2 < data.size()) {
            bool ok = false;
            const int v = QString::fromLatin1(data.mid(i + 1, 2)).toInt(&ok, 16);
            if (ok) {
                out += char(v);
                i += 2;
            } else {
                out += c;
            }
        } else {
            out += c;
        }
    }
    return out;
}

QString decodeHeader(const QString &value)
{
    static const QRegularExpression word(
        QStringLiteral("=\\?([^?]+)\\?([bBqQ])\\?([^?]*)\\?="));
    QString out;
    int last = 0;
    auto it = word.globalMatch(value);
    while (it.hasNext()) {
        const auto match = it.next();
        out += value.mid(last, match.capturedStart() - last);
        const QString charset = match.captured(1);
        const QString encoding = match.captured(2).toLower();
        const QString payload = match.captured(3);
        if (encoding == QStringLiteral("b"))
            out += fromBytes(QByteArray::fromBase64(payload.toLatin1()), charset);
        else
            out += fromBytes(decodeQuotedPrintableHeaderBytes(payload.toLatin1()), charset);
        last = match.capturedEnd();
    }
    out += value.mid(last);
    if (!out.contains(QStringLiteral("=?")))
        return out;
    return value;
}

QString headerValue(const QHash<QString, QString> &headers, const QString &key)
{
    return decodeHeader(headers.value(key.toLower()));
}

QHash<QString, QString> parseHeaders(const QByteArray &raw)
{
    QHash<QString, QString> headers;
    QString currentKey;
    const QStringList lines = QString::fromUtf8(raw).split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);
        if (line.isEmpty())
            break;
        if ((line.startsWith(QLatin1Char(' ')) || line.startsWith(QLatin1Char('\t')))
            && !currentKey.isEmpty()) {
            headers[currentKey] += QLatin1Char(' ') + line.trimmed();
            continue;
        }
        const int colon = line.indexOf(QLatin1Char(':'));
        if (colon <= 0)
            continue;
        currentKey = line.left(colon).trimmed().toLower();
        headers[currentKey] = line.mid(colon + 1).trimmed();
        if (currentKey == QStringLiteral("content-type")
            || currentKey == QStringLiteral("content-disposition")) {
            // Parameters may contain semicolons; keep the original string.
        }
    }
    return headers;
}

void splitHeaderBody(const QByteArray &raw, QByteArray *header, QByteArray *body)
{
    int pos = raw.indexOf("\r\n\r\n");
    int width = 4;
    if (pos < 0) {
        pos = raw.indexOf("\n\n");
        width = 2;
    }
    if (pos < 0) {
        *header = raw;
        body->clear();
        return;
    }
    *header = raw.left(pos);
    *body = raw.mid(pos + width);
}

QByteArray transferDecode(const QByteArray &data, const QString &encoding)
{
    const QString enc = encoding.trimmed().toLower();
    if (enc == QStringLiteral("base64")) {
        QByteArray clean;
        for (const char c : data) {
            if (c != ' ' && c != '\r' && c != '\n' && c != '\t')
                clean += c;
        }
        return QByteArray::fromBase64(clean);
    }
    if (enc == QStringLiteral("quoted-printable")) {
        QByteArray out;
        for (int i = 0; i < data.size(); ++i) {
            if (data.at(i) == '=') {
                if (i + 1 < data.size() && data.at(i + 1) == '\n') {
                    ++i;
                    continue;
                }
                if (i + 2 < data.size() && data.at(i + 1) == '\r' && data.at(i + 2) == '\n') {
                    i += 2;
                    continue;
                }
                if (i + 2 < data.size()) {
                    bool ok = false;
                    const int v = QString::fromLatin1(data.mid(i + 1, 2)).toInt(&ok, 16);
                    if (ok) {
                        out += char(v);
                        i += 2;
                        continue;
                    }
                }
            }
            out += data.at(i);
        }
        return out;
    }
    return data;
}

QList<QByteArray> splitBytes(const QByteArray &data, const QByteArray &needle)
{
    QList<QByteArray> out;
    int start = 0;
    while (start <= data.size()) {
        const int pos = data.indexOf(needle, start);
        if (pos < 0) {
            out << data.mid(start);
            break;
        }
        out << data.mid(start, pos - start);
        start = pos + needle.size();
    }
    return out;
}

// 解 HTML 实体：命名实体 + 十进制/十六进制数字实体。
QString decodeHtmlEntities(const QString &text)
{
    QString out;
    out.reserve(text.size());
    for (int i = 0; i < text.size(); ++i) {
        const QChar ch = text.at(i);
        if (ch != QLatin1Char('&')) {
            out += ch;
            continue;
        }
        const int semi = text.indexOf(QLatin1Char(';'), i + 1);
        if (semi < 0 || semi - i > 10) {
            out += ch;
            continue;
        }
        const QString entity = text.mid(i + 1, semi - i - 1);
        if (entity.startsWith(QLatin1Char('#'))) {
            bool ok = false;
            const bool hex = entity.size() > 1
                && (entity.at(1) == QLatin1Char('x') || entity.at(1) == QLatin1Char('X'));
            const uint raw = entity.mid(hex ? 2 : 1).toUInt(&ok, hex ? 16 : 10);
            if (ok && raw > 0 && raw <= 0x10FFFF) {
                const char32_t code = char32_t(raw);
                out += QString::fromUcs4(&code, 1);
                i = semi;
                continue;
            }
        } else {
            static const QHash<QString, QChar> named = {
                {QStringLiteral("nbsp"), QChar(0x00A0)}, {QStringLiteral("amp"), QLatin1Char('&')},
                {QStringLiteral("lt"), QLatin1Char('<')}, {QStringLiteral("gt"), QLatin1Char('>')},
                {QStringLiteral("quot"), QLatin1Char('"')}, {QStringLiteral("apos"), QLatin1Char('\'')},
            };
            const auto it = named.constFind(entity);
            if (it != named.constEnd()) {
                out += it.value();
                i = semi;
                continue;
            }
        }
        out += ch;
    }
    return out;
}

QString htmlToText(const QString &html)
{
    QString text = html;
    text.replace(QRegularExpression(QStringLiteral("<(script|style)[^>]*>.*?</\\1>"),
                                    QRegularExpression::CaseInsensitiveOption
                                        | QRegularExpression::DotMatchesEverythingOption),
                 QString());
    static const QRegularExpression blockTag(
        QStringLiteral("</?(p|div|br|li|tr|h[1-6]|blockquote)[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    text.replace(blockTag, QStringLiteral("\n"));
    text.replace(QRegularExpression(QStringLiteral("<[^>]+>")), QStringLiteral(" "));
    text = decodeHtmlEntities(text);
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    text.replace(QRegularExpression(QStringLiteral("[ \t]+")), QStringLiteral(" "));
    text.replace(QRegularExpression(QStringLiteral("\n[ \t]+")), QStringLiteral("\n"));
    text.replace(QRegularExpression(QStringLiteral("\n{3,}")), QStringLiteral("\n\n"));
    return text.trimmed();
}

QString paramValue(const QString &header, const QString &name)
{
    const QString lower = header.toLower();
    const QString key = name.toLower() + QLatin1Char('=');
    int pos = lower.indexOf(key);
    if (pos < 0)
        return {};
    pos += key.size();
    QString value;
    if (pos < header.size() && header.at(pos) == QLatin1Char('"')) {
        ++pos;
        const int end = header.indexOf(QLatin1Char('"'), pos);
        value = header.mid(pos, end < 0 ? -1 : end - pos);
    } else {
        const int end = header.indexOf(QLatin1Char(';'), pos);
        value = header.mid(pos, end < 0 ? -1 : end - pos).trimmed();
    }
    return decodeHeader(value);
}


QByteArray percentDecodeBytes(const QByteArray &data)
{
    QByteArray out;
    out.reserve(data.size());
    for (int i = 0; i < data.size(); ++i) {
        if (data.at(i) == '%' && i + 2 < data.size()) {
            bool ok = false;
            const int v = QString::fromLatin1(data.mid(i + 1, 2)).toInt(&ok, 16);
            if (ok) {
                out += char(v);
                i += 2;
                continue;
            }
        }
        out += data.at(i);
    }
    return out;
}

// RFC 2231：charset'language'percent-encoded（如 filename*=UTF-8''%E4%B8%AD.pdf）
QString decodeRfc2231(const QString &value)
{
    const QStringList parts = value.split(QLatin1Char('\''));
    QString charset = QStringLiteral("utf-8");
    QString encoded = value;
    if (parts.size() >= 3) {
        charset = parts.at(0);
        encoded = value.section(QLatin1Char('\''), 2);
    }
    return decodeText(percentDecodeBytes(encoded.toLatin1()), charset);
}

// 优先读 RFC 2231 的 name*=，其次普通 name=，最后解 RFC 2047 编码字。
QString decodedParamValue(const QString &header, const QString &name)
{
    const QString lower = header.toLower();
    const QString key = name.toLower() + QStringLiteral("*=");
    const int pos = lower.indexOf(key);
    if (pos >= 0) {
        int start = pos + key.size();
        int end = header.indexOf(QLatin1Char(';'), start);
        QString value = end < 0 ? header.mid(start) : header.mid(start, end - start);
        value = value.trimmed();
        if (value.startsWith(QLatin1Char('"'))) {
            value = value.mid(1);
            const int quote = value.indexOf(QLatin1Char('"'));
            if (quote >= 0)
                value = value.left(quote);
        }
        return decodeRfc2231(value);
    }
    const QString raw = paramValue(header, name);
    if (raw.isEmpty())
        return raw;
    return decodeHeader(raw);
}


// 阅读区用 Qt 富文本渲染 HTML，这里做最小限度清洗：脚本/样式/框架/事件属性/危险协议全部去掉，
// 远程图片不加载（QML Text 也取不到），避免“破图”和潜在隐私问题。
QString flattenPresentationTablesImpl(const QString &html)
{
    static const QRegularExpression tableOpen(QStringLiteral("<table\\b[^>]*>"),
                                              QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression tableTag(
        QStringLiteral("<\\s*(/?)\\s*table\\b[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression layoutTags(
        QStringLiteral("<\\s*/?\\s*(?:table|tbody|thead|tfoot|tr|td|th)\\b[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression rowEnd(QStringLiteral("</\\s*tr\\s*>"),
                                           QRegularExpression::CaseInsensitiveOption);

    QString out = html;
    int search = 0;
    while (true) {
        const QRegularExpressionMatch open = tableOpen.match(out, search);
        if (!open.hasMatch())
            break;
        const QString tag = open.captured(0);
        const QString lower = tag.toLower();
        const bool presentation = lower.contains(QStringLiteral("role=\"presentation\""))
            || lower.contains(QStringLiteral("role='presentation'"))
            || lower.contains(QStringLiteral("role=presentation"));
        if (!presentation) {
            search = open.capturedEnd();
            continue;
        }
        const int start = open.capturedStart();
        int depth = 0;
        int end = -1;
        auto it = tableTag.globalMatch(out, start);
        while (it.hasNext()) {
            const auto match = it.next();
            if (!match.captured(1).isEmpty()) {
                if (depth > 0)
                    --depth;
                if (depth == 0) {
                    end = match.capturedEnd();
                    break;
                }
            } else {
                ++depth;
            }
        }
        if (end < 0) {
            search = open.capturedEnd();
            continue;
        }
        QString region = out.mid(start, end - start);
        region.replace(rowEnd, QStringLiteral("<br>"));
        region.replace(layoutTags, QString());
        region.replace(QRegularExpression(QStringLiteral("(<br\\s*/?>\\s*){3,}"),
                                          QRegularExpression::CaseInsensitiveOption),
                       QStringLiteral("<br><br>"));
        out = out.left(start) + region + out.mid(end);
        search = start + region.size();
    }
    return out;
}

QString flattenSignatureCardsImpl(const QString &html)
{
    static const QRegularExpression divOpen(QStringLiteral("<div\\b[^>]*>"),
                                            QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression divTag(
        QStringLiteral("<\\s*(/?)\\s*div\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression rowEnd(QStringLiteral("</\\s*tr\\s*>"),
                                           QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression tableTags(
        QStringLiteral("<\\s*/?\\s*(?:table|tbody|thead|tfoot|tr|td|th)\\b[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);

    QString out = html;
    int search = 0;
    while (true) {
        const QRegularExpressionMatch open = divOpen.match(out, search);
        if (!open.hasMatch())
            break;
        const QString tag = open.captured(0).toLower();
        if (!tag.contains(QStringLiteral("qqmail_sign"))
            && !tag.contains(QStringLiteral("wemailsigcontent"))) {
            search = open.capturedEnd();
            continue;
        }
        const int start = open.capturedStart();
        // 按 div 深度找到签名容器的闭合位置；不能用“到邮件结尾”的粗略范围。
        int end = -1;
        int depth = 0;
        auto divIt = divTag.globalMatch(out, start);
        while (divIt.hasNext()) {
            const auto div = divIt.next();
            if (div.captured(1) == QStringLiteral("/")) {
                if (depth > 0)
                    --depth;
                if (depth == 0) {
                    end = div.capturedEnd();
                    break;
                }
            } else {
                ++depth;
            }
        }
        if (end < 0) {
            end = out.indexOf(QStringLiteral("mailplugin_quote"), start);
            if (end < 0)
                end = out.size();
        }
        QString region = out.mid(start, end - start);
        if (!region.contains(QStringLiteral("wecomOutCard"), Qt::CaseInsensitive)
            && !region.contains(QStringLiteral("wecom_custom_card"), Qt::CaseInsensitive)) {
            search = open.capturedEnd(); // 普通签名可能还依赖表格，不贸然拍平
            continue;
        }
        // 每个签名卡片是一行 <tr>：行结束换行；只去掉表格结构，<a> 等链接
        // 保留给后续协议过滤，联系人 mailto/主页仍可点击。
        region.replace(rowEnd, QStringLiteral("<br>"));
        region.replace(tableTags, QString());
        region.replace(QRegularExpression(QStringLiteral("(<br\\s*/?>\\s*){3,}"),
                                          QRegularExpression::CaseInsensitiveOption),
                       QStringLiteral("<br><br>"));
        region.replace(QRegularExpression(QStringLiteral("<hr\\b[^>]*>"),
                                          QRegularExpression::CaseInsensitiveOption),
                       QStringLiteral("<hr style=\"width:180px;margin-left:0;margin-right:auto;"
                                      "border:none;background:#E5E8EF;height:1px\">"));
        out = out.left(start) + region + out.mid(end);
        search = start + region.size();
    }
    return out;
}

QString sanitizeHtmlImpl(const QString &html, bool flattenLayout, int maxHtml)
{
    QString text = html;
    static const QRegularExpression dangerous(
        QStringLiteral("<\\s*(script|meta|link|title|iframe|object|embed|form|input|base)\\b[^>]*>.*?</\\s*\\1\\s*>"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    text.replace(dangerous, QString());
    text.replace(QRegularExpression(QStringLiteral("<\\s*(script|meta|link|title|iframe|object|embed|form|input|base)\\b[^>]*/?>"),
                                    QRegularExpression::CaseInsensitiveOption),
                 QString());
    // <style> 要保留给 WebEngine 还原邮件 CSS；Qt 富文本会忽略 style 块。
    // head 标签本身去掉，但不要连 style 内容一起删。
    text.replace(QRegularExpression(QStringLiteral("</?\\s*head\\b[^>]*>"),
                                    QRegularExpression::CaseInsensitiveOption),
                 QString());
    // CSS 里不能出现 @import / expression / behavior（WebEngine 也不执行脚本，
    // 但仍按最小攻击面清理）。
    text.replace(QRegularExpression(QStringLiteral("@import\\s+[^;]+;?"),
                                    QRegularExpression::CaseInsensitiveOption),
                 QString());
    text.replace(QRegularExpression(QStringLiteral("expression\\s*\\("),
                                    QRegularExpression::CaseInsensitiveOption),
                 QStringLiteral("("));
    text.replace(QRegularExpression(QStringLiteral("(?:behavior|-moz-binding)\\s*:[^;]+;?"),
                                    QRegularExpression::CaseInsensitiveOption),
                 QString());
    // 事件属性（onclick= 等）
    text.replace(QRegularExpression(QStringLiteral("\\s+on\\w+\\s*=\\s*(\"[^\"]*\"|'[^']*'|[^\\s>]+)"),
                                    QRegularExpression::CaseInsensitiveOption),
                 QString());
    // 危险协议
    text.replace(QRegularExpression(QStringLiteral("javascript\\s*:"), QRegularExpression::CaseInsensitiveOption),
                 QString());
    text.replace(QRegularExpression(QStringLiteral("vbscript\\s*:"), QRegularExpression::CaseInsensitiveOption),
                 QString());
    // body 的 bgcolor 会被 Qt 应用到正文背景，但 body text 颜色属性会被忽略，
    // 深色邮件就变成“深底深字”。这里去掉 body 属性：深色 body 用一层带白字的
    // div 包住正文，浅色 body 直接回到阅读器白底。
    static const QRegularExpression bodyRe(QStringLiteral("<\\s*body\\b([^>]*)>"),
                                           QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch bodyMatch = bodyRe.match(text);
    if (bodyMatch.hasMatch()) {
        const QString attrs = bodyMatch.captured(1);
        QString bg;
        const QRegularExpression bgRe(
            QStringLiteral("bgcolor\\s*=\\s*(\"#?[0-9a-zA-Z]+\"|'#?[0-9a-zA-Z]+'|#?[0-9a-zA-Z]+)"),
            QRegularExpression::CaseInsensitiveOption);
        const auto bgMatch = bgRe.match(attrs);
        if (bgMatch.hasMatch()) {
            bg = bgMatch.captured(1);
            bg.remove(QLatin1Char('"'));
            bg.remove(QLatin1Char('\''));
        }
        if (bg.isEmpty()) {
            const QRegularExpression bgStyle(
                QStringLiteral("background(?:-color)?\\s*:\\s*(#[0-9a-fA-F]{3,8})"),
                QRegularExpression::CaseInsensitiveOption);
            const auto styleMatch = bgStyle.match(attrs);
            if (styleMatch.hasMatch())
                bg = styleMatch.captured(1);
        }
        QColor color(bg);
        // 深色 body：保留背景色，加标记让阅读器把默认文字色切成白色；
        // 浅色/无背景：去掉 bgcolor，统一阅读器白底。
        if (color.isValid() && color.lightnessF() < 0.5) {
            text.replace(bodyRe, QStringLiteral("<body bgcolor=\"%1\" data-dearline-dark=\"1\">")
                                    .arg(color.name()));
        } else {
            text.replace(bodyRe, QStringLiteral("<body>"));
        }
    }
    // 图片默认加载：保留 http/https 与 data:image 图片，交给阅读器下载/内嵌；
    // 只过滤非图片协议，避免 javascript: 等进入富文本。
    static const QRegularExpression imgRe(QStringLiteral("<\\s*img\\b[^>]*>"),
                                          QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression srcRe(
        QStringLiteral("src\\s*=\\s*(\"[^\"]*\"|'[^']*'|[^\\s>]+)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression altRe(
        QStringLiteral("alt\\s*=\\s*(\"[^\"]*\"|'[^']*'|[^\\s>]+)"),
        QRegularExpression::CaseInsensitiveOption);
    {
        QString replaced;
        int cursor = 0;
        auto imgIt = imgRe.globalMatch(text);
        while (imgIt.hasNext()) {
            const auto match = imgIt.next();
            replaced += text.mid(cursor, match.capturedStart() - cursor);
            const QString tag = match.captured(0);
            const QRegularExpressionMatch srcMatch = srcRe.match(tag);
            QString src;
            if (srcMatch.hasMatch()) {
                src = srcMatch.captured(1);
                if ((src.startsWith(QLatin1Char('"')) && src.endsWith(QLatin1Char('"')))
                    || (src.startsWith(QLatin1Char('\'')) && src.endsWith(QLatin1Char('\''))))
                    src = src.mid(1, src.size() - 2);
            }
            const QString lower = src.trimmed().toLower();
            const bool safeImage = lower.startsWith(QStringLiteral("https://"))
                || lower.startsWith(QStringLiteral("http://"))
                || lower.startsWith(QStringLiteral("data:image/"));
            if (safeImage) {
                replaced += tag;
            } else {
                const QRegularExpressionMatch altMatch = altRe.match(tag);
                QString alt;
                if (altMatch.hasMatch()) {
                    alt = altMatch.captured(1);
                    if ((alt.startsWith(QLatin1Char('"')) && alt.endsWith(QLatin1Char('"')))
                        || (alt.startsWith(QLatin1Char('\'')) && alt.endsWith(QLatin1Char('\''))))
                        alt = alt.mid(1, alt.size() - 2);
                }
                alt = alt.trimmed().toHtmlEscaped();
                replaced += alt.isEmpty()
                    ? QStringLiteral("<span style=\"color:#98A2B3\">[图片]</span>")
                    : QStringLiteral("<span style=\"color:#98A2B3\">[图片：%1]</span>").arg(alt);
            }
            cursor = match.capturedEnd();
        }
        replaced += text.mid(cursor);
        text = replaced;
    }
    // Qt 富文本不会把 pre/code 默认映射到等宽字体，显式补一个 span。
    const QString monoStyle =
        QStringLiteral("<span style=\"font-family:Menlo,Consolas,'DejaVu Sans Mono',monospace\">");
    text.replace(QRegularExpression(QStringLiteral("<\\s*pre\\b[^>]*>"),
                                    QRegularExpression::CaseInsensitiveOption),
                 QStringLiteral("<pre>") + monoStyle);
    text.replace(QRegularExpression(QStringLiteral("</\\s*pre\\s*>"),
                                    QRegularExpression::CaseInsensitiveOption),
                 QStringLiteral("</span></pre>"));
    text.replace(QRegularExpression(QStringLiteral("<\\s*code\\b[^>]*>"),
                                    QRegularExpression::CaseInsensitiveOption),
                 QStringLiteral("<code>") + monoStyle);
    text.replace(QRegularExpression(QStringLiteral("</\\s*code\\s*>"),
                                    QRegularExpression::CaseInsensitiveOption),
                 QStringLiteral("</span></code>"));
    // 常见语义标签补基础样式（Qt 不认 mark/ins 的默认样式）。
    text.replace(QRegularExpression(QStringLiteral("<\\s*mark\\b[^>]*>"),
                                    QRegularExpression::CaseInsensitiveOption),
                 QStringLiteral("<span style=\"background-color:#FFF3CD;color:#664D03\">"));
    text.replace(QRegularExpression(QStringLiteral("</\\s*mark\\s*>"),
                                    QRegularExpression::CaseInsensitiveOption),
                 QStringLiteral("</span>"));
    text.replace(QRegularExpression(QStringLiteral("<\\s*ins\\b[^>]*>"),
                                    QRegularExpression::CaseInsensitiveOption),
                 QStringLiteral("<u>"));
    text.replace(QRegularExpression(QStringLiteral("</\\s*ins\\s*>"),
                                    QRegularExpression::CaseInsensitiveOption),
                 QStringLiteral("</u>"));
    if (flattenLayout) {
        text = flattenPresentationTablesImpl(text);
        text = flattenSignatureCardsImpl(text);
    }
    // 只保留 http/https/mailto 链接，其它 href 去掉
    static const QRegularExpression hrefRe(
        QStringLiteral("href\\s*=\\s*(\"[^\"]*\"|'[^']*'|[^\\s>]+)"),
        QRegularExpression::CaseInsensitiveOption);
    QString out;
    int last = 0;
    auto it = hrefRe.globalMatch(text);
    while (it.hasNext()) {
        const auto match = it.next();
        out += text.mid(last, match.capturedStart() - last);
        QString value = match.captured(1);
        QString plain = value;
        if (plain.startsWith(QLatin1Char('"')) || plain.startsWith(QLatin1Char('\'')))
            plain = plain.mid(1, plain.size() - 2);
        const QString lower = plain.trimmed().toLower();
        const bool safe = lower.startsWith(QStringLiteral("http://"))
            || lower.startsWith(QStringLiteral("https://"))
            || lower.startsWith(QStringLiteral("mailto:"));
        if (safe)
            out += match.captured(0);
        last = match.capturedEnd();
    }
    out += text.mid(last);
    // Qt TextEdit 路径限制在 256 KB；WebEngine 路径允许较大的内嵌截图，
    // 但要避免无限膨胀。截断时尽量落在完整标签边界，避免留下半个标签。
    if (out.size() > maxHtml) {
        int cut = out.lastIndexOf(QLatin1Char('>'), maxHtml);
        if (cut < maxHtml / 2)
            cut = maxHtml - 1;
        out.truncate(cut + 1);
    }
    return out;
}

QString sanitizeHtml(const QString &html)
{
    return sanitizeHtmlImpl(html, true, 256 * 1024);
}

QString sanitizeHtmlForWeb(const QString &html)
{
    // KC 认证这类带内嵌终端截图的长回复，原始 HTML 约 3 MB；QtWebEngine
    // 需要完整结构（尤其闭合 blockquote），否则会渲染出长竖线和错位。
    return sanitizeHtmlImpl(html, false, 16 * 1024 * 1024);
}

QString contentTypeOf(const QHash<QString, QString> &headers)
{
    const QString type = headers.value(QStringLiteral("content-type")).toLower();
    const int semi = type.indexOf(QLatin1Char(';'));
    return (semi < 0 ? type : type.left(semi)).trimmed();
}

QString charsetOf(const QHash<QString, QString> &headers)
{
    return paramValue(headers.value(QStringLiteral("content-type")), QStringLiteral("charset"));
}

void parsePart(const Part &part, int depth, Mail &mail, bool *hasText, bool *hasHtml,
               QString *htmlBody)
{
    if (depth > 6)
        return;
    QString type = contentTypeOf(part.headers);
    if (type.isEmpty())
        type = QStringLiteral("text/plain"); // RFC 2045 默认值
    const QString encoding = part.headers.value(QStringLiteral("content-transfer-encoding"));
    const QByteArray decoded = transferDecode(part.body, encoding);

    if (type.startsWith(QStringLiteral("multipart/"))) {
        const QString boundary = paramValue(part.headers.value(QStringLiteral("content-type")),
                                            QStringLiteral("boundary"));
        if (boundary.isEmpty())
            return;
        const QByteArray marker = (QStringLiteral("--") + boundary).toUtf8();
        const QList<QByteArray> chunks = splitBytes(decoded, marker);
        for (int i = 1; i < chunks.size(); ++i) {
            QByteArray chunk = chunks.at(i);
            if (chunk.startsWith("--"))
                break;
            if (chunk.startsWith("\r\n"))
                chunk = chunk.mid(2);
            else if (chunk.startsWith("\n"))
                chunk = chunk.mid(1);
            QByteArray header;
            QByteArray body;
            splitHeaderBody(chunk, &header, &body);
            Part child;
            child.headers = parseHeaders(header);
            child.body = body;
            parsePart(child, depth + 1, mail, hasText, hasHtml, htmlBody);
        }
        return;
    }

    const QString disposition = part.headers.value(QStringLiteral("content-disposition")).toLower();
    QString filename = decodedParamValue(part.headers.value(QStringLiteral("content-disposition")),
                                        QStringLiteral("filename"));
    if (filename.isEmpty())
        filename = decodedParamValue(part.headers.value(QStringLiteral("content-type")),
                                     QStringLiteral("name"));

    if (!filename.isEmpty() || disposition.startsWith(QStringLiteral("attachment"))) {
        if (filename.isEmpty())
            filename = QStringLiteral("attachment");
        Attachment a;
        a.name = filename;
        a.mime = type;
        a.size = decoded.size();
        mail.attachments << a;
        return;
    }
    if (type.startsWith(QStringLiteral("text/plain")) && !*hasText) {
        QString text = fromBytes(decoded, charsetOf(part.headers));
        while (text.endsWith(QLatin1Char('\n')) || text.endsWith(QLatin1Char('\r')))
            text.chop(1);
        mail.body = text;
        *hasText = true;
        return;
    }
    if (type.startsWith(QStringLiteral("text/html")) && !*hasHtml) {
        *htmlBody = fromBytes(decoded, charsetOf(part.headers));
        *hasHtml = true;
        return;
    }
}

QStringList splitAddresses(const QString &value)
{
    QStringList out;
    QString current;
    bool quoted = false;
    int angle = 0;
    for (const QChar &c : value) {
        if (c == QLatin1Char('"'))
            quoted = !quoted;
        else if (!quoted && c == QLatin1Char('<'))
            ++angle;
        else if (!quoted && c == QLatin1Char('>'))
            --angle;
        if (!quoted && angle == 0 && c == QLatin1Char(',')) {
            if (!current.trimmed().isEmpty())
                out << current.trimmed();
            current.clear();
            continue;
        }
        current += c;
    }
    if (!current.trimmed().isEmpty())
        out << current.trimmed();
    return out;
}

void parseAddress(const QString &value, QString *name, QString *email)
{
    const int lt = value.indexOf(QLatin1Char('<'));
    const int gt = value.lastIndexOf(QLatin1Char('>'));
    if (lt >= 0 && gt > lt) {
        *email = value.mid(lt + 1, gt - lt - 1).trimmed();
        *name = value.left(lt).trimmed();
        if (name->startsWith(QLatin1Char('"')) && name->endsWith(QLatin1Char('"')))
            *name = name->mid(1, name->size() - 2);
        *name = decodeHeader(*name);
    } else {
        *email = value.trimmed();
        name->clear();
    }
}

QDateTime parseDate(const QString &value)
{
    QString text = value.trimmed();
    if (text.isEmpty())
        return {};
    // RFC 2822 允许在时区后跟注释，例如 "+0800 (CST)"。Qt::RFC2822Date
    // 对尾部注释不宽容，之前整批邮件因此回退成“同步时间”。
    static const QRegularExpression comment(QStringLiteral("\\([^)]*\\)"));
    text.remove(comment);
    text = text.simplified();
    if (text.isEmpty())
        return {};
    QDateTime dt = QDateTime::fromString(text, Qt::RFC2822Date);
    if (!dt.isValid()) {
        const QStringList formats = {
            QStringLiteral("ddd, d MMM yyyy HH:mm:ss Z"),
            QStringLiteral("d MMM yyyy HH:mm:ss Z"),
            QStringLiteral("ddd, d MMM yyyy HH:mm:ss t"),
            QStringLiteral("d MMM yyyy HH:mm:ss t"),
            QStringLiteral("ddd, d MMM yyyy HH:mm:ss"),
            QStringLiteral("d MMM yyyy HH:mm:ss"),
        };
        for (const QString &format : formats) {
            dt = QDateTime::fromString(text, format);
            if (dt.isValid())
                break;
        }
    }
    return dt.isValid() ? dt.toLocalTime() : QDateTime();
}

// RFC 2045：base64 正文每行最多 76 个字符，否则部分服务器会拒绝或截断。
QString wrappedBase64(const QByteArray &data)
{
    const QByteArray raw = data.toBase64();
    QString out;
    for (int i = 0; i < raw.size(); i += 76)
        out += QString::fromLatin1(raw.mid(i, 76)) + QStringLiteral("\r\n");
    if (raw.isEmpty())
        out += QStringLiteral("\r\n");
    return out;
}

QString messageIdToken(const QString &value)
{
    QString token = value.trimmed();
    if (token.startsWith(QLatin1Char('<')) && token.endsWith(QLatin1Char('>')))
        token = token.mid(1, token.size() - 2);
    return token;
}

QString encodedHeader(const QString &value)
{
    bool ascii = true;
    for (const QChar &c : value) {
        if (c.unicode() > 127) {
            ascii = false;
            break;
        }
    }
    if (ascii)
        return value;
    return QStringLiteral("=?UTF-8?B?")
        + QString::fromLatin1(value.toUtf8().toBase64()) + QStringLiteral("?=");
}

// 文件名参数：ASCII 直接用引号形式；含中文等非 ASCII 时同时写 RFC 2231 的 name*=
// （部分邮件客户端不认 RFC 2047 编码的参数）。
QString encodedParamName(const QString &param, const QString &value)
{
    bool ascii = true;
    for (const QChar &c : value) {
        if (c.unicode() > 127) {
            ascii = false;
            break;
        }
    }
    if (ascii) {
        QString escaped = value;
        escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
        escaped.replace(QLatin1Char('"'), QStringLiteral("\\\""));
        return param + QStringLiteral("=\"") + escaped + QLatin1Char('"');
    }
    QString fallback;
    fallback.reserve(value.size());
    for (const QChar &c : value)
        fallback += c.unicode() > 127 ? QLatin1Char('_') : c;
    QString encoded;
    const QByteArray bytes = value.toUtf8();
    for (const char ch : bytes) {
        const uchar uc = uchar(ch);
        if ((uc >= 'a' && uc <= 'z') || (uc >= 'A' && uc <= 'Z') || (uc >= '0' && uc <= '9')
            || uc == '-' || uc == '_' || uc == '.' || uc == '~') {
            encoded += QLatin1Char(char(uc));
        } else {
            encoded += QLatin1Char('%') + QString::fromLatin1(QByteArray::number(uc, 16).rightJustified(2, '0').toUpper());
        }
    }
    return param + QStringLiteral("=\"") + fallback + QStringLiteral("\"; ") + param
        + QStringLiteral("*=UTF-8''") + encoded;
}

// 纯文本正文编码：内核列表要求补丁以 7bit/8bit inline 纯文本出现，不能用 base64。
// 规则：全 ASCII 且行不超 998 -> 7bit 原样；否则 quoted-printable；极端长行退回 base64。
struct EncodedTextPart
{
    QByteArray headers;
    QByteArray payload;
};

QByteArray toCrlf(const QByteArray &data)
{
    QByteArray out;
    out.reserve(data.size() + 8);
    for (int i = 0; i < data.size(); ++i) {
        const char c = data.at(i);
        if (c == '\r') {
            if (i + 1 < data.size() && data.at(i + 1) == '\n')
                ++i;
            out += "\r\n";
        } else if (c == '\n') {
            out += "\r\n";
        } else {
            out += c;
        }
    }
    return out;
}

QByteArray quotedPrintableEncode(const QByteArray &data)
{
    QByteArray out;
    out.reserve(data.size() * 2);
    int lineLength = 0;
    auto appendToken = [&out, &lineLength](const QByteArray &token) {
        if (lineLength + token.size() > 74) {
            out += "=\r\n";
            lineLength = 0;
        }
        out += token;
        lineLength += token.size();
    };
    for (int i = 0; i < data.size(); ++i) {
        const uchar c = uchar(data.at(i));
        if (c == '\r' && i + 1 < data.size() && data.at(i + 1) == '\n') {
            out += "\r\n";
            lineLength = 0;
            ++i;
            continue;
        }
        if (c == '\n') {
            out += "\r\n";
            lineLength = 0;
            continue;
        }
        const bool lineEnd = (i + 1 >= data.size()) || data.at(i + 1) == '\n'
            || (data.at(i + 1) == '\r' && i + 2 < data.size() && data.at(i + 2) == '\n');
        if ((c == ' ' || c == '\t') && lineEnd) {
            appendToken(QByteArray("=") + QByteArray::number(c, 16).rightJustified(2, '0').toUpper());
        } else if (c < 32 || c > 126 || c == '=') {
            appendToken(QByteArray("=") + QByteArray::number(c, 16).rightJustified(2, '0').toUpper());
        } else {
            appendToken(QByteArray(1, char(c)));
        }
    }
    return out;
}

EncodedTextPart encodeTextPart(const QString &text)
{
    EncodedTextPart part;
    const QByteArray crlf = toCrlf(text.toUtf8());
    bool ascii = true;
    bool longLine = false;
    int lineLength = 0;
    for (int i = 0; i < crlf.size(); ++i) {
        const char c = crlf.at(i);
        if (c == '\r' && i + 1 < crlf.size() && crlf.at(i + 1) == '\n') {
            lineLength = 0;
            ++i;
            continue;
        }
        if (uchar(c) > 126 || (uchar(c) < 32 && c != '\t'))
            ascii = false;
        if (++lineLength > 998)
            longLine = true;
    }
    if (ascii && !longLine) {
        part.headers = "Content-Type: text/plain; charset=UTF-8\r\n"
                       "Content-Transfer-Encoding: 7bit\r\n\r\n";
        part.payload = crlf;
        return part;
    }
    if (!longLine) {
        part.headers = "Content-Type: text/plain; charset=UTF-8\r\n"
                       "Content-Transfer-Encoding: quoted-printable\r\n\r\n";
        part.payload = quotedPrintableEncode(crlf);
        return part;
    }
    part.headers = "Content-Type: text/plain; charset=UTF-8\r\n"
                   "Content-Transfer-Encoding: base64\r\n\r\n";
    part.payload = wrappedBase64(crlf).toLatin1();
    return part;
}

} // namespace

QString MimeParser::flattenSignatureCards(const QString &html)
{
    return flattenSignatureCardsImpl(html);
}

QString MimeParser::flattenPresentationTables(const QString &html)
{
    return flattenPresentationTablesImpl(html);
}

QString escapeHtmlText(const QString &text)
{
    QString out = text;
    out.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
    out.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
    out.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
    out.replace(QLatin1Char('"'), QStringLiteral("&quot;"));
    return out;
}

// 纯文本 -> 简单 HTML：空行分段，段内换行变 <br>，URL 自动加链接。
QString htmlFromPlainText(const QString &text)
{
    static const QRegularExpression paragraphBreak(QStringLiteral("\\n[ \\t]*\\n+"));
    static const QRegularExpression urlRe(QStringLiteral("(https?://[^\\s<&]+)"));
    QString out;
    const QStringList paragraphs = text.split(paragraphBreak);
    for (const QString &raw : paragraphs) {
        QString p = escapeHtmlText(raw.trimmed());
        if (p.isEmpty())
            continue;
        QString linked;
        int last = 0;
        auto it = urlRe.globalMatch(p);
        while (it.hasNext()) {
            const auto match = it.next();
            linked += p.mid(last, match.capturedStart() - last);
            const QString url = match.captured(1);
            linked += QStringLiteral("<a href=\"") + url + QStringLiteral("\">") + url + QStringLiteral("</a>");
            last = match.capturedEnd();
        }
        linked += p.mid(last);
        linked.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
        out += QStringLiteral("<p>") + linked + QStringLiteral("</p>\n");
    }
    if (out.isEmpty())
        out = QStringLiteral("<p></p>\n");
    return out;
}

bool collectAttachment(const Part &part, int depth, const QString &name, QByteArray *data,
                         QString *mime, int occurrence, int *matched)
{
    if (depth > 6)
        return false;
    QString type = contentTypeOf(part.headers);
    if (type.isEmpty())
        type = QStringLiteral("text/plain"); // RFC 2045 默认值
    const QString encoding = part.headers.value(QStringLiteral("content-transfer-encoding"));
    const QByteArray decoded = transferDecode(part.body, encoding);

    if (type.startsWith(QStringLiteral("multipart/"))) {
        const QString boundary = paramValue(part.headers.value(QStringLiteral("content-type")),
                                            QStringLiteral("boundary"));
        if (boundary.isEmpty())
            return false;
        const QByteArray marker = (QStringLiteral("--") + boundary).toUtf8();
        const QList<QByteArray> chunks = splitBytes(decoded, marker);
        for (int i = 1; i < chunks.size(); ++i) {
            QByteArray chunk = chunks.at(i);
            if (chunk.startsWith("--"))
                break;
            if (chunk.startsWith("\r\n"))
                chunk = chunk.mid(2);
            else if (chunk.startsWith("\n"))
                chunk = chunk.mid(1);
            QByteArray header;
            QByteArray body;
            splitHeaderBody(chunk, &header, &body);
            Part child;
            child.headers = parseHeaders(header);
            child.body = body;
            if (collectAttachment(child, depth + 1, name, data, mime, occurrence, matched))
                return true;
        }
        return false;
    }

    QString filename = decodedParamValue(part.headers.value(QStringLiteral("content-disposition")),
                                        QStringLiteral("filename"));
    if (filename.isEmpty())
        filename = decodedParamValue(part.headers.value(QStringLiteral("content-type")),
                                     QStringLiteral("name"));
    if (filename != name)
        return false;
    ++(*matched);
    if (*matched <= occurrence)
        return false;
    *data = decoded;
    if (mime)
        *mime = type;
    return true;
}

Mail MimeParser::parse(const QByteArray &raw, const QString &accountId,
                       const QString &folder, QString *error)
{
    Mail mail;
    mail.accountId = accountId;
    mail.folder = folder;
    QByteArray header;
    QByteArray body;
    splitHeaderBody(raw, &header, &body);
    Part root;
    root.headers = parseHeaders(header);
    root.body = body;

    const QString from = headerValue(root.headers, QStringLiteral("from"));
    parseAddress(from, &mail.fromName, &mail.fromEmail);
    if (mail.fromName.isEmpty())
        mail.fromName = mail.fromEmail;

    const QStringList to = splitAddresses(headerValue(root.headers, QStringLiteral("to")));
    for (const QString &address : to) {
        QString name;
        QString email;
        parseAddress(address, &name, &email);
        if (!email.isEmpty())
            mail.to << (name.isEmpty() ? email : name + QStringLiteral(" <") + email + QStringLiteral(">"));
    }
    const QStringList cc = splitAddresses(headerValue(root.headers, QStringLiteral("cc")));
    for (const QString &address : cc) {
        QString name;
        QString email;
        parseAddress(address, &name, &email);
        if (!email.isEmpty())
            mail.cc << (name.isEmpty() ? email : name + QStringLiteral(" <") + email + QStringLiteral(">"));
    }

    mail.subject = headerValue(root.headers, QStringLiteral("subject"));
    {
        QString replyName;
        QString replyEmail;
        parseAddress(headerValue(root.headers, QStringLiteral("reply-to")), &replyName, &replyEmail);
        mail.replyTo = replyEmail;
        QString listId = headerValue(root.headers, QStringLiteral("list-id")).trimmed();
        if (listId.startsWith(QLatin1Char('<')) && listId.endsWith(QLatin1Char('>')))
            listId = listId.mid(1, listId.size() - 2).trimmed();
        mail.listId = listId;
        const QString listPost = headerValue(root.headers, QStringLiteral("list-post"));
        static const QRegularExpression mailtoRe(QStringLiteral("<mailto:([^>]+)>"),
                                                 QRegularExpression::CaseInsensitiveOption);
        const auto match = mailtoRe.match(listPost);
        if (match.hasMatch())
            mail.listPost = match.captured(1).trimmed();
    }
    mail.date = parseDate(headerValue(root.headers, QStringLiteral("date")));
    if (!mail.date.isValid())
        mail.date = QDateTime::currentDateTime();
    mail.messageId = messageIdToken(headerValue(root.headers, QStringLiteral("message-id")));
    mail.inReplyTo = messageIdToken(headerValue(root.headers, QStringLiteral("in-reply-to")));
    static const QRegularExpression idRe(QStringLiteral("<([^>]+)>"));
    const QString references = headerValue(root.headers, QStringLiteral("references"));
    auto refIt = idRe.globalMatch(references);
    while (refIt.hasNext())
        mail.references << refIt.next().captured(1);
    if (!mail.inReplyTo.isEmpty() && !mail.references.contains(mail.inReplyTo))
        mail.references << mail.inReplyTo;
    if (!mail.references.isEmpty())
        mail.threadId = mail.references.first();
    else if (!mail.messageId.isEmpty())
        mail.threadId = mail.messageId;
    mail.threadId = messageIdToken(mail.threadId);

    bool hasText = false;
    bool hasHtml = false;
    QString html;
    parsePart(root, 0, mail, &hasText, &hasHtml, &html);
    if (hasHtml && !html.trimmed().isEmpty()) {
        mail.bodyHtml = sanitizeHtml(html);
        mail.bodyHtmlWeb = sanitizeHtmlForWeb(html);
    }
    if (!hasText && hasHtml)
        mail.body = htmlToText(html);
    if (mail.body.trimmed().isEmpty() && hasHtml)
        mail.body = htmlToText(html);
    if (mail.body.isEmpty() && error)
        *error = QStringLiteral("邮件没有可显示的正文");
    mail.avatar.clear(); // 头像缩写由 Mail::avatarText() 按名字生成
    return mail;
}

QByteArray MimeParser::build(const Mail &mail, const QString &fromName,
                             const QString &fromEmail)
{
    const QString boundary = QStringLiteral("----dearline-")
        + QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString messageId = mail.messageId.isEmpty()
        ? QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral("@dearline.local")
        : mail.messageId;
    QString out;
    out += QStringLiteral("From: ")
        + (fromName.isEmpty() ? encodedHeader(fromEmail)
                              : encodedHeader(fromName) + QStringLiteral(" <") + fromEmail + QStringLiteral(">"))
        + QStringLiteral("\r\n");
    QStringList encodedRecipients;
    for (const QString &recipient : mail.to) {
        QString name;
        QString email;
        parseAddress(recipient, &name, &email);
        if (email.isEmpty())
            encodedRecipients << recipient;
        else if (name.isEmpty())
            encodedRecipients << email;
        else
            encodedRecipients << encodedHeader(name) + QStringLiteral(" <") + email + QStringLiteral(">");
    }
    out += QStringLiteral("To: ") + encodedRecipients.join(QStringLiteral(", ")) + QStringLiteral("\r\n");
    if (!mail.cc.isEmpty()) {
        QStringList encodedCc;
        for (const QString &recipient : mail.cc) {
            QString name;
            QString email;
            parseAddress(recipient, &name, &email);
            if (email.isEmpty())
                encodedCc << recipient;
            else if (name.isEmpty())
                encodedCc << email;
            else
                encodedCc << encodedHeader(name) + QStringLiteral(" <") + email + QStringLiteral(">");
        }
        out += QStringLiteral("Cc: ") + encodedCc.join(QStringLiteral(", ")) + QStringLiteral("\r\n");
    }
    out += QStringLiteral("Subject: ") + encodedHeader(mail.subject) + QStringLiteral("\r\n");
    const QDateTime date = mail.date.isValid() ? mail.date : QDateTime::currentDateTime();
    out += QStringLiteral("Date: ") + date.toString(Qt::RFC2822Date) + QStringLiteral("\r\n");
    out += QStringLiteral("Message-ID: <") + messageId + QStringLiteral(">\r\n");
    if (!mail.inReplyTo.isEmpty())
        out += QStringLiteral("In-Reply-To: <") + messageIdToken(mail.inReplyTo) + QStringLiteral(">\r\n");
    if (!mail.references.isEmpty()) {
        QStringList refs;
        for (const QString &ref : mail.references) {
            const QString token = messageIdToken(ref);
            if (!token.isEmpty())
                refs << QStringLiteral("<") + token + QStringLiteral(">");
        }
        if (!refs.isEmpty())
            out += QStringLiteral("References: ") + refs.join(QStringLiteral(" ")) + QStringLiteral("\r\n");
    }
    out += QStringLiteral("MIME-Version: 1.0\r\n");

    // HTML 正文时用 multipart/alternative 同时带纯文本与 HTML 两份，收件方任选其一。
    const QString altBoundary = boundary + QStringLiteral("-alt");
    auto bodySection = [&]() {
        QString s;
        const EncodedTextPart plain = encodeTextPart(mail.body);
        if (mail.bodyHtml.isEmpty()) {
            s += QString::fromLatin1(plain.headers);
            s += QString::fromLatin1(plain.payload);
            return s;
        }
        s += QStringLiteral("Content-Type: multipart/alternative; boundary=\"")
            + altBoundary + QStringLiteral("\"\r\n\r\n");
        s += QStringLiteral("--") + altBoundary + QStringLiteral("\r\n");
        s += QString::fromLatin1(plain.headers);
        s += QString::fromLatin1(plain.payload);
        if (!s.endsWith(QStringLiteral("\r\n")))
            s += QStringLiteral("\r\n");
        s += QStringLiteral("--") + altBoundary + QStringLiteral("\r\n");
        s += QStringLiteral("Content-Type: text/html; charset=UTF-8\r\n");
        s += QStringLiteral("Content-Transfer-Encoding: base64\r\n\r\n");
        s += wrappedBase64(mail.bodyHtml.toUtf8());
        s += QStringLiteral("--") + altBoundary + QStringLiteral("--\r\n");
        return s;
    };

    if (mail.attachments.isEmpty()) {
        out += bodySection();
        return out.toUtf8();
    }

    out += QStringLiteral("Content-Type: multipart/mixed; boundary=\"") + boundary + QStringLiteral("\"\r\n\r\n");
    out += QStringLiteral("--") + boundary + QStringLiteral("\r\n");
    out += bodySection();
    for (const Attachment &a : mail.attachments) {
        QByteArray data;
        if (!a.localPath.isEmpty()) {
            QFile file(a.localPath);
            if (file.open(QIODevice::ReadOnly))
                data = file.readAll();
        }
        out += QStringLiteral("--") + boundary + QStringLiteral("\r\n");
        out += QStringLiteral("Content-Type: ") + (a.mime.isEmpty() ? QStringLiteral("application/octet-stream") : a.mime)
            + QStringLiteral("; ") + encodedParamName(QStringLiteral("name"), a.name) + QStringLiteral("\r\n");
        out += QStringLiteral("Content-Disposition: attachment; ")
            + encodedParamName(QStringLiteral("filename"), a.name) + QStringLiteral("\r\n");
        out += QStringLiteral("Content-Transfer-Encoding: base64\r\n\r\n");
        out += wrappedBase64(data);
    }
    out += QStringLiteral("--") + boundary + QStringLiteral("--\r\n");
    return out.toUtf8();
}

bool MimeParser::extractAttachment(const QByteArray &raw, const QString &name,
                                   QByteArray *data, QString *mime, int occurrence)
{
    if (!data || occurrence < 0)
        return false;
    data->clear();
    QByteArray header;
    QByteArray body;
    splitHeaderBody(raw, &header, &body);
    Part root;
    root.headers = parseHeaders(header);
    root.body = body;
    int matched = 0;
    return collectAttachment(root, 0, name, data, mime, occurrence, &matched);
}


QString MimeParser::textToHtml(const QString &text)
{
    return htmlFromPlainText(text);
}

} // namespace Dearline
