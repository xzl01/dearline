#include "core/AssistantService.h"

#include <QSignalSpy>
#include <QtTest>

using namespace Dearline;

class AssistantTest : public QObject
{
    Q_OBJECT

private slots:
    void oneShotUsesConfiguredCommand()
    {
        qputenv("DEARLINE_ASSISTANT_CMD", "/bin/echo");
        AssistantService service;
        QSignalSpy result(&service, &AssistantService::resultReady);
        QSignalSpy failed(&service, &AssistantService::failed);
        service.run(QStringLiteral("hello-agent"));
        QTRY_VERIFY_WITH_TIMEOUT(result.count() + failed.count() > 0, 5000);
        QCOMPARE(failed.count(), 0);
        QVERIFY(result.first().at(0).toString().contains(QStringLiteral("hello-agent")));
        qunsetenv("DEARLINE_ASSISTANT_CMD");
    }

    void missingCommandReportsError()
    {
        qputenv("DEARLINE_ASSISTANT_CMD", "/definitely/not/a/real/agent");
        AssistantService service;
        QSignalSpy result(&service, &AssistantService::resultReady);
        QSignalSpy failed(&service, &AssistantService::failed);
        service.run(QStringLiteral("hello"));
        QTRY_VERIFY_WITH_TIMEOUT(result.count() + failed.count() > 0, 5000);
        QCOMPARE(result.count(), 0);
        QVERIFY(!failed.first().at(0).toString().isEmpty());
        qunsetenv("DEARLINE_ASSISTANT_CMD");
    }

    void httpErrorOutputIsFailure()
    {
        qputenv("DEARLINE_ASSISTANT_CMD", "/bin/echo HTTP 400: model is not supported");
        AssistantService service;
        QSignalSpy result(&service, &AssistantService::resultReady);
        QSignalSpy failed(&service, &AssistantService::failed);
        service.run(QStringLiteral("hello"));
        QTRY_VERIFY_WITH_TIMEOUT(result.count() + failed.count() > 0, 5000);
        QCOMPARE(result.count(), 0);
        QVERIFY(failed.first().at(0).toString().contains(QStringLiteral("HTTP 400")));
        qunsetenv("DEARLINE_ASSISTANT_CMD");
    }

    void commandDetectionPrefersExplicitOverride()
    {
        qputenv("DEARLINE_ASSISTANT_CMD", "/bin/echo {prompt}");
        QCOMPARE(AssistantService::detectCommand(), QStringLiteral("/bin/echo {prompt}"));
        qunsetenv("DEARLINE_ASSISTANT_CMD");
    }
};

QTEST_GUILESS_MAIN(AssistantTest)
#include "tst_assistant.moc"
