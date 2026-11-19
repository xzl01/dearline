// 轻量性能基准：不参与测试，手动运行观察数据规模下的耗时。
// 用法: ./dearline-bench [邮件数] [可选数据目录]
#include "core/MailStore.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QTemporaryDir>
#include <cstdio>

using namespace Dearline;

namespace {

double ms(const QElapsedTimer &timer)
{
    return double(timer.nsecsElapsed()) / 1e6;
}

Mail makeMail(int index, const QString &accountId)
{
    Mail mail;
    mail.accountId = accountId;
    mail.remoteUid = QString::number(index + 1);
    mail.remoteFolder = QStringLiteral("INBOX");
    mail.messageId = QStringLiteral("<bench-%1@example.com>").arg(index);
    mail.fromName = QStringLiteral("发件人 %1").arg(index % 173);
    mail.fromEmail = QStringLiteral("sender%1@example.com").arg(index % 173);
    mail.to = {QStringLiteral("me@dearline.app")};
    mail.subject = QStringLiteral("第 %1 封邮件：设计评审与同步进度").arg(index);
    mail.body = QStringLiteral("正文内容 %1。").arg(index) + QString(400, QLatin1Char('内'));
    mail.date = QDateTime::currentDateTime().addSecs(-index * 60);
    if (index % 7 == 0)
        mail.unread = false;
    return mail;
}

QString makeAccount(MailStore &store)
{
    const QString accountId = store.createAccount(QStringLiteral("基准"),
                                                  QStringLiteral("bench@example.com"), QString());
    store.setCurrentAccount(accountId);
    return accountId;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const int count = argc > 1 ? QString::fromLatin1(argv[1]).toInt() : 3000;
    QTemporaryDir dir;
    if (!dir.isValid())
        return 1;
    const QString root = argc > 2 ? QString::fromLatin1(argv[2]) : dir.path();

    QList<Mail> mails;
    mails.reserve(count);

    MailStore single;
    QString error;
    if (!single.open(root + QStringLiteral("/single"), &error)) {
        std::fprintf(stderr, "打开失败: %s\n", qPrintable(error));
        return 1;
    }
    const QString singleAccount = makeAccount(single);
    for (int i = 0; i < count; ++i)
        mails << makeMail(i, singleAccount);

    QElapsedTimer timer;
    timer.start();
    for (const Mail &mail : mails)
        single.upsertRemoteMail(mail);
    const double perMail = ms(timer);
    std::printf("逐条 upsert %d 封: %.1f ms (%.3f ms/封)\n", count, perMail, perMail / count);

    MailStore store;
    if (!store.open(root + QStringLiteral("/batch"), &error)) {
        std::fprintf(stderr, "打开失败: %s\n", qPrintable(error));
        return 1;
    }
    const QString accountId = makeAccount(store);
    QList<Mail> batch;
    batch.reserve(count);
    for (int i = 0; i < count; ++i)
        batch << makeMail(i, accountId);

    timer.restart();
    const int inserted = store.upsertRemoteMails(batch);
    std::printf("批量 upsert %d 封: %.1f ms (新增 %d)\n", count, ms(timer), inserted);

    timer.restart();
    const int again = store.upsertRemoteMails(batch);
    std::printf("重复批量 upsert（去重）: %.1f ms (新增 %d)\n", ms(timer), again);

    timer.restart();
    const int rowCount = store.model()->count();
    std::printf("rebuild 列表: %.1f ms, 行数 %d\n", ms(timer), rowCount);

    timer.restart();
    const QVariantList found = store.searchMails(QStringLiteral("设计评审"), 50);
    std::printf("搜索中文关键词: %.1f ms, 命中 %d\n", ms(timer), int(found.size()));

    timer.restart();
    const QVariantList labelSearch = store.searchMails(QStringLiteral("from:sender12 subject:第"), 50);
    std::printf("组合搜索: %.1f ms, 命中 %d\n", ms(timer), int(labelSearch.size()));

    timer.restart();
    const QSet<QString> uids = store.knownRemoteUids(accountId, QStringLiteral("INBOX"));
    std::printf("已知 UID 集合: %.1f ms, %d 个\n", ms(timer), int(uids.size()));

    timer.restart();
    store.setFolder(QStringLiteral("starred"));
    std::printf("切换文件夹（重建列表）: %.1f ms, 行数 %d\n", ms(timer), store.model()->count());
    timer.restart();
    store.setFolder(QStringLiteral("inbox"));
    std::printf("切回收件箱（重建列表）: %.1f ms, 行数 %d\n", ms(timer), store.model()->count());
    timer.restart();
    store.setUnreadOnly(true);
    std::printf("只看未读（重建列表）: %.1f ms, 行数 %d\n", ms(timer), store.model()->count());
    timer.restart();
    store.setUnreadOnly(false);
    std::printf("恢复全部（重建列表）: %.1f ms, 行数 %d\n", ms(timer), store.model()->count());
    timer.restart();
    store.setQuery(QStringLiteral("设计评审"));
    std::printf("搜索过滤（重建列表）: %.1f ms, 行数 %d\n", ms(timer), store.model()->count());
    timer.restart();
    store.setQuery(QString());
    std::printf("清除搜索（重建列表）: %.1f ms, 行数 %d\n", ms(timer), store.model()->count());

    timer.restart();
    if (store.model()->count() > 0) {
        const QString firstId = store.model()->data(store.model()->index(0, 0),
                                                    MailListModel::IdRole).toString();
        store.markRead({firstId}, true);
    }
    std::printf("标记已读: %.1f ms\n", ms(timer));

    timer.restart();
    MailStore reopened;
    if (!reopened.open(root + QStringLiteral("/batch"), &error)) {
        std::fprintf(stderr, "重新打开失败: %s\n", qPrintable(error));
        return 1;
    }
    std::printf("重新打开并加载: %.1f ms, %d 封\n", ms(timer), reopened.model()->count());
    return 0;
}
