#include "core/SearchQuery.h"

#include <QtTest>

using namespace Dearline;

namespace {

Mail sampleMail()
{
    Mail m;
    m.id = QStringLiteral("m-1");
    m.fromName = QStringLiteral("林激");
    m.fromEmail = QStringLiteral("lin.ji@xindong.design");
    m.to = {QStringLiteral("我 <me@dearline.app>"),
            QStringLiteral("张璐 <zhang.lu@xindong.design>")};
    m.subject = QStringLiteral("本周设计评审");
    m.body = QStringLiteral("评审安排在周五 14:30，请带附件。");
    m.folder = QStringLiteral("inbox");
    m.labels = {QStringLiteral("project")};
    m.unread = true;
    m.starred = true;
    Attachment a;
    a.name = QStringLiteral("agenda.pdf");
    a.mime = QStringLiteral("application/pdf");
    a.size = 1024;
    m.attachments = {a};
    return m;
}

} // namespace

class SearchQueryTest : public QObject
{
    Q_OBJECT

private slots:
    void parsesOperators()
    {
        const SearchQuery q = SearchQuery::parse(QStringLiteral(
            "from:lin to:zhang subject:评审 body:14:30 label:project folder:inbox "
            "has:attachment is:unread is:starred 留白"));
        QCOMPARE(q.from, QStringLiteral("lin"));
        QCOMPARE(q.to, QStringLiteral("zhang"));
        QCOMPARE(q.subject, QStringLiteral("评审"));
        QCOMPARE(q.body, QStringLiteral("14:30"));
        QCOMPARE(q.label, QStringLiteral("project"));
        QCOMPARE(q.folder, QStringLiteral("inbox"));
        QVERIFY(q.hasAttachment);
        QVERIFY(q.unread);
        QVERIFY(q.starred);
        QVERIFY(!q.read);
        QCOMPARE(q.text, QStringLiteral("留白"));
        QVERIFY(!q.isEmpty());
    }

    void parsesQuotedPhrases()
    {
        const SearchQuery q = SearchQuery::parse(QStringLiteral(
            "subject:\"本周 设计\" from:\"林 激\" \"hello world\""));
        QCOMPARE(q.subject, QStringLiteral("本周 设计"));
        QCOMPARE(q.from, QStringLiteral("林 激"));
        QCOMPARE(q.text, QStringLiteral("hello world"));
    }

    void unknownKeysStayAsText()
    {
        const SearchQuery q = SearchQuery::parse(QStringLiteral(
            "is:unknown unknown:value from: has:file"));
        QCOMPARE(q.text, QStringLiteral("is:unknown unknown:value from: has:file"));
        QVERIFY(q.from.isEmpty());
        QVERIFY(!q.hasAttachment);
        QVERIFY(!q.unread);
    }

    void emptyQueries()
    {
        QVERIFY(SearchQuery().isEmpty());
        QVERIFY(SearchQuery::parse(QStringLiteral("   ")).isEmpty());
        QVERIFY(!SearchQuery::parse(QStringLiteral("评审")).isEmpty());
        QVERIFY(!SearchQuery::parse(QStringLiteral("is:read")).isEmpty());
    }

    void matchesText()
    {
        const Mail m = sampleMail();
        QVERIFY(SearchQuery::parse(QStringLiteral("评审")).matches(m));
        QVERIFY(SearchQuery::parse(QStringLiteral("设计")).matches(m));
        QVERIFY(SearchQuery::parse(QStringLiteral("lin.ji")).matches(m));
        QVERIFY(SearchQuery::parse(QStringLiteral("XINDONG.DESIGN")).matches(m));
        QVERIFY(SearchQuery::parse(QStringLiteral("张璐")).matches(m));
        QVERIFY(SearchQuery::parse(QStringLiteral("14:30")).matches(m));
        QVERIFY(!SearchQuery::parse(QStringLiteral("不存在")).matches(m));
    }

    void matchesFieldOperators()
    {
        const Mail m = sampleMail();
        QVERIFY(SearchQuery::parse(QStringLiteral("from:林")).matches(m));
        QVERIFY(SearchQuery::parse(QStringLiteral("from:lin.ji@xindong.design")).matches(m));
        QVERIFY(!SearchQuery::parse(QStringLiteral("from:张璐")).matches(m));
        QVERIFY(SearchQuery::parse(QStringLiteral("to:张璐")).matches(m));
        QVERIFY(!SearchQuery::parse(QStringLiteral("to:王捷")).matches(m));
        QVERIFY(SearchQuery::parse(QStringLiteral("subject:设计")).matches(m));
        QVERIFY(!SearchQuery::parse(QStringLiteral("subject:会议")).matches(m));
        QVERIFY(SearchQuery::parse(QStringLiteral("body:附件")).matches(m));
        QVERIFY(!SearchQuery::parse(QStringLiteral("body:会议")).matches(m));
    }

    void matchesFlags()
    {
        Mail m = sampleMail();
        QVERIFY(SearchQuery::parse(QStringLiteral("has:attachment")).matches(m));
        QVERIFY(SearchQuery::parse(QStringLiteral("is:unread")).matches(m));
        QVERIFY(SearchQuery::parse(QStringLiteral("is:starred")).matches(m));
        QVERIFY(!SearchQuery::parse(QStringLiteral("is:read")).matches(m));

        m.unread = false;
        QVERIFY(SearchQuery::parse(QStringLiteral("is:read")).matches(m));
        QVERIFY(!SearchQuery::parse(QStringLiteral("is:unread")).matches(m));

        m.attachments.clear();
        QVERIFY(!SearchQuery::parse(QStringLiteral("has:attachment")).matches(m));
    }

    void matchesFolderAndLabel()
    {
        const Mail m = sampleMail();
        QVERIFY(SearchQuery::parse(QStringLiteral("folder:inbox")).matches(m));
        QVERIFY(SearchQuery::parse(QStringLiteral("folder:INBOX")).matches(m));
        QVERIFY(!SearchQuery::parse(QStringLiteral("folder:sent")).matches(m));
        QVERIFY(SearchQuery::parse(QStringLiteral("label:project")).matches(m));
        QVERIFY(SearchQuery::parse(QStringLiteral("label:PROJECT")).matches(m));
        QVERIFY(SearchQuery::parse(QStringLiteral("label:项目")).matches(m));
        QVERIFY(!SearchQuery::parse(QStringLiteral("label:subscription")).matches(m));
    }

    void combinesConditions()
    {
        const Mail m = sampleMail();
        QVERIFY(SearchQuery::parse(QStringLiteral("from:林 is:unread has:attachment 评审")).matches(m));
        QVERIFY(!SearchQuery::parse(QStringLiteral("from:林 is:read 评审")).matches(m));
        QVERIFY(!SearchQuery::parse(QStringLiteral("from:林 folder:sent")).matches(m));
    }
};

QTEST_GUILESS_MAIN(SearchQueryTest)
#include "tst_search.moc"
