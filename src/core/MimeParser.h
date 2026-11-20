#pragma once

#include "core/MailTypes.h"

#include <QByteArray>
#include <QString>

namespace Dearline {

class MimeParser
{
public:
    static Mail parse(const QByteArray &raw, const QString &accountId,
                      const QString &folder, QString *error = nullptr);
    static QByteArray build(const Mail &mail, const QString &fromName,
                            const QString &fromEmail);

    // 把纯文本转成简单 HTML（段落 + 换行 + 链接），用于「HTML 格式发送」。
    static QString textToHtml(const QString &text);

    // 企微/QQ 邮件签名卡片用多层 table 排版，Qt 富文本会把列宽压扁成竖排
    // （“万莫斯”被拆成多行）。把签名区域里的表格拍平成普通行内文本；
    // 只处理 qqmail_sign 内的 wecomOutCard 结构，普通邮件表格不受影响。
    static QString flattenSignatureCards(const QString &html);
    // 把 role="presentation" 的纯布局表格拍平成普通块，修复 Qt 嵌套表格
    // 把 Apple 等通知邮件正文压成单字竖排的问题。
    static QString flattenPresentationTables(const QString &html);

    // 从原始邮件里取出指定文件名的附件内容（按文件名精确匹配）。
    // occurrence 用于同名附件：0 是第一个，1 是第二个……
    static bool extractAttachment(const QByteArray &raw, const QString &name, QByteArray *data,
                                  QString *mime = nullptr, int occurrence = 0);
};

} // namespace Dearline
