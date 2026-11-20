#include "agent/AgentServer.h"
#include "agent/RuntimeInfo.h"
#include "core/AppController.h"
#include "core/AppLog.h"
#include "core/MailStore.h"

#include <QCommandLineParser>
#include <QDir>
#include <QScreen>
#include <QElapsedTimer>
#include <QSslSocket>

#ifdef Q_OS_MACOS
#include "macos/windowstyle.h"
#endif

#ifdef DEARLINE_HAVE_WEBENGINE
#include <QtWebEngineQuick/QtWebEngineQuick>
#endif

#include <cstdio>
#include <functional>
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTimer>
#include <QDebug>
#include <functional>
#include <memory>

using namespace Dearline;

namespace {

void applyAppFont()
{
    const QStringList families = QFontDatabase::families();
    const QStringList preferred = {
        QStringLiteral("Noto Sans CJK SC"),
        QStringLiteral("Source Han Sans SC"),
        QStringLiteral("PingFang SC"),
        QStringLiteral("Noto Sans"),
    };
    for (const QString &family : preferred) {
        if (families.contains(family)) {
            QFont font(family);
            font.setPixelSize(14);
            QGuiApplication::setFont(font);
            return;
        }
    }
}

} // namespace

namespace {

int preScreenshotScale(int argc, char *argv[])
{
    for (int i = 1; i + 1 < argc; ++i) {
        if (qstrcmp(argv[i], "--screenshot-scale") == 0)
            return qBound(1, QByteArray(argv[i + 1]).toInt(), 4);
    }
    return 1;
}

} // namespace

namespace {

// QML 里由 Repeater / ListView 创建的元素不一定挂在 QObject 父子树上，
// 所以自检统一走可视项树（childItems）查找 objectName。
QQuickItem *findItemByName(QQuickItem *root, const QString &name)
{
    if (!root)
        return nullptr;
    if (root->objectName() == name)
        return root;
    const QList<QQuickItem *> children = root->childItems();
    for (QQuickItem *child : children) {
        if (QQuickItem *hit = findItemByName(child, name))
            return hit;
    }
    return nullptr;
}

void collectItemsByName(QQuickItem *root, const QString &name, QVector<QQuickItem *> *out)
{
    if (!root)
        return;
    if (root->objectName() == name)
        out->append(root);
    const QList<QQuickItem *> children = root->childItems();
    for (QQuickItem *child : children)
        collectItemsByName(child, name, out);
}

} // namespace

int main(int argc, char *argv[])
{
    const int shotScale = preScreenshotScale(argc, argv);
    if (shotScale > 1)
        qputenv("QT_SCALE_FACTOR", QByteArray::number(shotScale));

#ifdef DEARLINE_HAVE_WEBENGINE
    // WebEngine 必须在 QGuiApplication 之前初始化。
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    // 当前分发是 ad-hoc 签名，没有 Developer ID/Team ID，Chromium helper 的
    // macOS sandbox 无法启动（helper 会被系统杀掉）。只能关闭 Chromium sandbox；
    // 邮件 HTML 已经过清洗、脚本会被移除，仍保持 JS 关闭后的最小攻击面。
    qputenv("QTWEBENGINE_DISABLE_SANDBOX", "1");
    if (qEnvironmentVariable("QT_QPA_PLATFORM") == QStringLiteral("offscreen")) {
        qputenv("QTWEBENGINE_CHROMIUM_FLAGS", "--disable-gpu --no-sandbox --disable-dev-shm-usage");
    }
    QtWebEngineQuick::initialize();
#endif

    QGuiApplication app(argc, argv);

    // 不再依赖 DTK / Chameleon：所有平台统一用 Qt Quick Controls 自带的 Fusion。
    // Linux 上标准 Qt 安装没有 Chameleon 模块，强制选择它会导致启动失败。
    QQuickStyle::setStyle(QStringLiteral("Fusion"));

    QCoreApplication::setApplicationName(QStringLiteral("Dearline"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));
    QCoreApplication::setOrganizationName(QStringLiteral("Dearline"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("见信"));
    applyAppFont();

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("见信 Dearline - 原生 agent 邮件客户端"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption dataDirOpt(QStringLiteral("data-dir"), QStringLiteral("数据目录"), QStringLiteral("dir"));
    QCommandLineOption qmlOpt(QStringLiteral("qml-dir"), QStringLiteral("从目录加载 QML（开发用）"), QStringLiteral("dir"));
    QCommandLineOption sizeOpt(QStringLiteral("size"), QStringLiteral("窗口尺寸 WxH"), QStringLiteral("size"));
    QCommandLineOption shotOpt(QStringLiteral("screenshot"), QStringLiteral("渲染一帧并保存为 PNG 后退出"), QStringLiteral("path"));
    QCommandLineOption delayOpt(QStringLiteral("screenshot-delay"), QStringLiteral("截图延迟（毫秒）"), QStringLiteral("ms"), QStringLiteral("700"));
    QCommandLineOption socketOpt(QStringLiteral("socket"), QStringLiteral("agent socket 路径"), QStringLiteral("path"));
    QCommandLineOption noAgentOpt(QStringLiteral("no-agent"), QStringLiteral("不启动 agent 服务"));
    QCommandLineOption resetOpt(QStringLiteral("reset"), QStringLiteral("清空本地邮件数据后启动"));
    QCommandLineOption demoOpt(QStringLiteral("demo"), QStringLiteral("写入演示邮件（默认是空邮箱）"));
    QCommandLineOption logOpt(QStringLiteral("log"), QStringLiteral("把运行日志写入文件（密码会脱敏）"), QStringLiteral("path"));
    QCommandLineOption stateOpt(QStringLiteral("dump-state"), QStringLiteral("将界面状态写入 JSON"), QStringLiteral("path"));
    QCommandLineOption uiStateOpt(QStringLiteral("state"), QStringLiteral("启动后打开的界面状态（compose/settings/agent/reply/search）"), QStringLiteral("name"));
    QCommandLineOption shotScaleOpt(QStringLiteral("screenshot-scale"), QStringLiteral("以 N 倍分辨率渲染后平滑缩小（默认 1）"), QStringLiteral("n"), QStringLiteral("1"));
    QCommandLineOption selfCheckOpt(QStringLiteral("self-check"), QStringLiteral("检查关键界面组件与布局后退出（UI 回归用）"));
    QCommandLineOption sslCheckOpt(QStringLiteral("ssl-check"), QStringLiteral("检查 TLS 后端是否可用后退出（打包验收用）"));
    parser.addOptions({dataDirOpt, qmlOpt, sizeOpt, shotOpt, delayOpt, socketOpt, noAgentOpt, resetOpt, logOpt,
                       demoOpt, stateOpt, uiStateOpt, shotScaleOpt, selfCheckOpt, sslCheckOpt});
    parser.process(app);

    // 打包验收：确认分发包里的 TLS 插件能被 Qt 找到。
    if (parser.isSet(sslCheckOpt)) {
        const bool ok = QSslSocket::supportsSsl();
        std::printf("ssl=%d\n", ok ? 1 : 0);
        std::printf("backends=%s\n", QSslSocket::availableBackends().join(QLatin1Char(',')).toUtf8().constData());
        return ok ? 0 : 2;
    }

    // DEARLINE_TRACE=1 时输出启动各阶段耗时，便于定位首帧慢的问题。
    QElapsedTimer traceTimer;
    const bool traceEnabled = qEnvironmentVariableIsSet("DEARLINE_TRACE");
    if (traceEnabled)
        traceTimer.start();
    auto traceAt = [&traceTimer, traceEnabled](const char *label) {
        if (traceEnabled)
            std::fprintf(stderr, "[trace] %s: %lld ms\n", label,
                         static_cast<long long>(traceTimer.elapsed()));
    };

    const bool screenshotMode = parser.isSet(shotOpt);
    traceAt("命令行解析完成");
    QString dataDir = parser.isSet(dataDirOpt)
        ? parser.value(dataDirOpt)
        : QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dataDir.isEmpty())
        dataDir = QDir::current().absoluteFilePath(QStringLiteral("data"));

    if (parser.isSet(resetOpt)) {
        QFile::remove(dataDir + QStringLiteral("/mail.db"));
        QFile::remove(dataDir + QStringLiteral("/mail.db-wal"));
        QFile::remove(dataDir + QStringLiteral("/mail.db-shm"));
    }

    if (parser.isSet(logOpt)) {
        Dearline::AppLog::init(parser.value(logOpt));
        Dearline::AppLog::line(QStringLiteral("app"),
                                QStringLiteral("启动 %1 构建 %2，数据目录 %3")
                                    .arg(QCoreApplication::applicationVersion(),
                                         QStringLiteral(DEARLINE_BUILD_STAMP), dataDir));
    }

    MailStore store;
    store.setDemoSeed(parser.isSet(demoOpt));
    QString error;
    if (!store.open(dataDir, &error)) {
        qCritical().noquote() << QStringLiteral("无法打开邮箱数据: %1").arg(error);
        return 1;
    }

    traceAt("数据打开完成");

    AppController controller(&store);
    AgentServer agent(&store, &controller);
    if (!parser.isSet(noAgentOpt)) {
        const QString socketPath = parser.isSet(socketOpt) ? parser.value(socketOpt) : defaultSocketPath();
        QString agentError;
        if (!agent.listen(socketPath, &agentError))
            qWarning().noquote() << QStringLiteral("agent 服务启动失败: %1").arg(agentError);
        else
            qInfo().noquote() << QStringLiteral("agent socket: %1").arg(socketPath);
    }

    traceAt("控制器与 Agent 就绪");

    QQmlApplicationEngine engine;
#ifdef Q_OS_MACOS
    // 分发包把 Qt QML 模块放在 Contents/Resources/qml；早期打包/部分部署工具
    // 会写到 Contents/qml。两个路径都显式加入，避免默认启动时找不到
    // QtQuick.Controls 等模块。
    {
        const QString appDir = QCoreApplication::applicationDirPath();
        const QStringList qmlCandidates = {
            appDir + QStringLiteral("/../Resources/qml"),
            appDir + QStringLiteral("/../qml"),
        };
        for (const QString &candidate : qmlCandidates) {
            if (QDir(candidate).exists())
                engine.addImportPath(candidate);
        }
        QCoreApplication::addLibraryPath(appDir + QStringLiteral("/../PlugIns"));
    }
#endif
    engine.rootContext()->setContextProperty(QStringLiteral("store"), &store);
    engine.rootContext()->setContextProperty(QStringLiteral("app"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("agentServer"), &agent);
    engine.rootContext()->setContextProperty(QStringLiteral("appVersion"), QCoreApplication::applicationVersion());
    engine.rootContext()->setContextProperty(QStringLiteral("buildStamp"), QStringLiteral(DEARLINE_BUILD_STAMP));
    engine.rootContext()->setContextProperty(QStringLiteral("headless"), screenshotMode);
    engine.rootContext()->setContextProperty(QStringLiteral("startupState"), parser.value(uiStateOpt));

    QUrl url(QStringLiteral("qrc:/qml/Main.qml"));
    if (parser.isSet(qmlOpt)) {
        const QString dir = parser.value(qmlOpt);
        url = QUrl::fromLocalFile(QDir(dir).absoluteFilePath(QStringLiteral("Main.qml")));
    }
    traceAt("QML 引擎准备完成");

    engine.load(url);
    traceAt("QML 加载完成");
    if (engine.rootObjects().isEmpty()) {
        qCritical() << "QML 加载失败";
        return 2;
    }

    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (!window) {
        qCritical() << "根对象不是 Window";
        return 2;
    }
    agent.setWindow(window);
#ifdef Q_OS_MACOS
    // 顶栏颜色与 Theme.qml 的 topBar 保持一致，标题栏才不会和顶栏出现色差。
    dearline_apply_macos_window_style(window, QColor(QStringLiteral("#F0F4FE")));
#endif
    traceAt("窗口对象就绪");
    if (traceEnabled) {
        QObject::connect(window, &QQuickWindow::beforeSynchronizing, window, [&traceTimer]() {
            static int count = 0;
            if (count++ < 3)
                std::fprintf(stderr, "[trace] beforeSynchronizing #%d: %lld ms\n", count,
                             static_cast<long long>(traceTimer.elapsed()));
        }, Qt::DirectConnection);
        QObject::connect(window, &QQuickWindow::frameSwapped, window, [&traceTimer]() {
            static int count = 0;
            if (count++ < 3)
                std::fprintf(stderr, "[trace] frameSwapped #%d: %lld ms\n", count,
                             static_cast<long long>(traceTimer.elapsed()));
        }, Qt::DirectConnection);
        QObject::connect(window, &QQuickWindow::sceneGraphInitialized, window, [&traceTimer]() {
            std::fprintf(stderr, "[trace] sceneGraphInitialized: %lld ms\n",
                         static_cast<long long>(traceTimer.elapsed()));
        }, Qt::DirectConnection);
    }

    if (parser.isSet(sizeOpt)) {
        const QStringList wh = parser.value(sizeOpt).split(QLatin1Char('x'));
        if (wh.size() == 2) {
            window->setWidth(wh.at(0).toInt());
            window->setHeight(wh.at(1).toInt());
        }
    }

    else {
        // 记住上次的窗口大小与位置；没有记录就用 QML 里的默认尺寸。
        const int savedW = store.meta(QStringLiteral("windowWidth")).toInt();
        const int savedH = store.meta(QStringLiteral("windowHeight")).toInt();
        const int savedX = store.meta(QStringLiteral("windowX")).toInt();
        const int savedY = store.meta(QStringLiteral("windowY")).toInt();
        if (savedW >= 800 && savedH >= 600) {
            window->setWidth(savedW);
            window->setHeight(savedH);
        }
        if ((savedX != 0 || savedY != 0) && window->screen()) {
            const QRect avail = window->screen()->availableGeometry();
            const QPoint pos(savedX, savedY);
            if (avail.adjusted(-40, -40, 40, 40).contains(pos))
                window->setPosition(pos);
        }
    }

    // UI 冒烟检查：关键组件必须存在，且尺寸/位置符合设计稿。
    // 用于防止「重构时把某个组件静默删掉」这类回归（例如侧栏的写邮件按钮）。
    if (parser.isSet(selfCheckOpt)) {
        QTimer::singleShot(400, &app, [window]() {
            int failures = 0;
            const auto near = [](double value, double expected, double tolerance = 1.5) {
                return qAbs(value - expected) <= tolerance;
            };
            const auto findItem = [&](const char *name) -> QQuickItem * {
                QQuickItem *item = findItemByName(window->contentItem(), QString::fromLatin1(name));
                if (!item) {
                    std::fprintf(stderr, "[self-check] 缺少组件: %s\n", name);
                    ++failures;
                }
                return item;
            };
            const auto expectSize = [&](QQuickItem *item, const char *name, double w, double h) {
                if (!item)
                    return;
                if (near(item->width(), w) && near(item->height(), h)) {
                    std::fprintf(stderr, "[self-check] OK %-16s %.0fx%.0f\n", name, item->width(), item->height());
                    return;
                }
                std::fprintf(stderr, "[self-check] 尺寸不符 %s: %.0fx%.0f（期望 %.0fx%.0f）\n",
                             name, item->width(), item->height(), w, h);
                ++failures;
            };

            expectSize(findItem("topBar"), "topBar", window->width(), 70);
            expectSize(findItem("sidebar"), "sidebar", 270, window->height() - 70);
            expectSize(findItem("mailListPane"), "mailListPane", 460, window->height() - 70);
            expectSize(findItem("reader"), "reader", window->width() - 270 - 460, window->height() - 70);

            QQuickItem *composeButton = findItem("composeButton");
            if (composeButton) {
                expectSize(composeButton, "composeButton", 234, 62);
                if (!near(composeButton->y(), 85)) {
                    std::fprintf(stderr, "[self-check] 写邮件按钮位置不对: y=%.0f（期望 85）\n", composeButton->y());
                    ++failures;
                }
            }
            QQuickItem *accountBox = findItem("accountBox");
            if (accountBox)
                expectSize(accountBox, "accountBox", 234, 48);
            QQuickItem *nav = findItem("navScroll");
            if (nav && nav->y() < 150) {
                std::fprintf(stderr, "[self-check] 侧栏导航起点不对: y=%.0f（应 >= 150）\n", nav->y());
                ++failures;
            }

            const char *dialogs[] = {"composeDialog", "settingsDialog", "labelDialog", "sourceDialog",
                                     "todoDialog", "accountDialog", "mailAccountDialog", "confirmDialog",
                                     "agentPanel"};
            for (const char *name : dialogs)
                findItem(name);

            // 自检失败时打印一次可视项树，方便定位是哪个组件没建出来。
            std::function<void(QQuickItem *, int)> dumpTree = [&](QQuickItem *item, int depth) {
                if (!item || depth > 8)
                    return;
                const auto name = item->objectName().toLatin1();
                std::fprintf(stderr, "%*s%s [%s]\n", depth * 2, "", name.constData(),
                             item->metaObject()->className());
                const auto children = item->childItems();
                for (QQuickItem *child : children)
                    dumpTree(child, depth + 1);
            };
            const auto maybeDump = [&]() {
                if (failures > 0) {
                    std::fprintf(stderr, "[self-check] 可视项树：\n");
                    dumpTree(window->contentItem(), 0);
                }
            };

            QVector<QQuickItem *> sidebarRows;
            collectItemsByName(window->contentItem(), QStringLiteral("sidebarRow"), &sidebarRows);
            if (sidebarRows.size() < 8) {
                std::fprintf(stderr, "[self-check] 侧栏行数不足: %lld\n",
                             static_cast<long long>(sidebarRows.size()));
                ++failures;
            } else {
                expectSize(sidebarRows.first(), "sidebarRow", 270, 53);
            }

            QVector<QQuickItem *> listRows;
            collectItemsByName(window->contentItem(), QStringLiteral("mailListItem"), &listRows);
            if (listRows.isEmpty()) {
                std::fprintf(stderr, "[self-check] 邮件列表没有渲染出行（自检请带 --demo）\n");
                ++failures;
            } else {
                expectSize(listRows.first(), "mailListItem", 460, 112);
                const QPointF top = listRows.first()->mapToItem(window->contentItem(), QPointF(0, 0));
                if (!near(top.y(), 148, 3)) {
                    std::fprintf(stderr, "[self-check] 列表首行起点不对: y=%.0f（期望 148）\n", top.y());
                    ++failures;
                }
            }

            // 阅读区关键元素（设计稿不变量：正文首行/附件卡/按钮的相对位置）。
            QQuickItem *readerItem = findItemByName(window->contentItem(), QStringLiteral("reader"));
            const auto checkPlacement = [&](QQuickItem *item, const char *name, double offsetY, double tolerance) {
                if (!item || !readerItem)
                    return;
                const QPointF p = item->mapToItem(window->contentItem(), QPointF(0, 0));
                const QPointF origin = readerItem->mapToItem(window->contentItem(), QPointF(0, 0));
                const double expected = origin.y() + offsetY;
                if (near(p.x(), origin.x() + 30, 2) && near(p.y(), expected, tolerance)) {
                    std::fprintf(stderr, "[self-check] OK %-16s y=%.0f\n", name, p.y());
                    return;
                }
                std::fprintf(stderr, "[self-check] 位置不符 %s: (%.0f, %.0f)，期望 x≈%.0f y≈%.0f\n",
                             name, p.x(), p.y(), origin.x() + 30, expected);
                ++failures;
            };
            checkPlacement(findItemByName(window->contentItem(), QStringLiteral("readerSubject")),
                           "readerSubject", 91, 8);
            checkPlacement(findItemByName(window->contentItem(), QStringLiteral("attachmentCard")),
                           "attachmentCard", 495, 8);
            checkPlacement(findItemByName(window->contentItem(), QStringLiteral("replyButton")),
                           "replyButton", 625, 8);
            QQuickItem *readerBody = findItemByName(window->contentItem(), QStringLiteral("readerBody"));
            if (!readerBody || readerBody->width() <= 0) {
                std::fprintf(stderr, "[self-check] 阅读区正文缺失\n");
                ++failures;
            } else {
                std::fprintf(stderr, "[self-check] OK %-16s w=%.0f\n", "readerBody",
                             readerBody->width());
            }

            QVector<QQuickItem *> actions;
            collectItemsByName(window->contentItem(), QStringLiteral("actionButton"), &actions);
            if (actions.size() < 3) {
                std::fprintf(stderr, "[self-check] 阅读区工具栏按钮不足: %lld\n",
                             static_cast<long long>(actions.size()));
                ++failures;
            }

            maybeDump();
            std::fprintf(stderr, "[self-check] %s（失败 %d 项）\n", failures == 0 ? "PASS" : "FAIL", failures);
            QCoreApplication::exit(failures == 0 ? 0 : 1);
        });
    }

    // 退出时把当前窗口几何写回数据目录，下次启动恢复。
    QObject::connect(&app, &QCoreApplication::aboutToQuit, [&store, window]() {
        store.setMeta(QStringLiteral("windowWidth"), QString::number(window->width()));
        store.setMeta(QStringLiteral("windowHeight"), QString::number(window->height()));
        store.setMeta(QStringLiteral("windowX"), QString::number(window->x()));
        store.setMeta(QStringLiteral("windowY"), QString::number(window->y()));
    });
    if (parser.isSet(stateOpt) && screenshotMode) {
        const QString path = parser.value(stateOpt);
        QTimer::singleShot(300, &app, [&controller, &store, path]() {
            QJsonObject state;
            state.insert(QStringLiteral("folder"), store.folder());
            state.insert(QStringLiteral("selectedId"), controller.selectedId());
            state.insert(QStringLiteral("inboxUnread"), store.inboxUnread());
            state.insert(QStringLiteral("count"), store.model()->count());
            state.insert(QStringLiteral("socket"), QString());
            QFile file(path);
            if (file.open(QIODevice::WriteOnly))
                file.write(QJsonDocument(state).toJson(QJsonDocument::Indented));
        });
    }

    if (screenshotMode) {
        const QString path = parser.value(shotOpt);
        const int delay = parser.value(delayOpt).toInt();
        auto grab = std::make_shared<std::function<void(int)>>();
        *grab = [window, path, grab, shotScale](int attempt) {
            QElapsedTimer grabTimer;
            grabTimer.start();
            QImage image = window->grabWindow();
            std::fprintf(stderr, "[trace] grabWindow: %lld ms\n",
                         static_cast<long long>(grabTimer.elapsed()));
            if (!image.isNull() && shotScale > 1)
                image = image.scaled(image.width() / shotScale, image.height() / shotScale,
                                     Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            if (image.isNull() || image.width() == 0) {
                if (attempt < 5) {
                    QTimer::singleShot(150, [grab, attempt]() { (*grab)(attempt + 1); });
                    return;
                }
                qWarning() << "截图失败";
                QCoreApplication::exit(3);
                return;
            }
            if (!image.save(path)) {
                qWarning() << "无法保存截图" << path;
                QCoreApplication::exit(4);
                return;
            }
            qInfo().noquote() << QStringLiteral("截图已保存 %1 (%2x%3)").arg(path).arg(image.width()).arg(image.height());
            QCoreApplication::quit();
        };
        QTimer::singleShot(delay, &app, [grab, traceAt]() {
            traceAt("截图定时器触发");
            (*grab)(0);
        });
    }

    QTimer::singleShot(0, &app, [traceAt]() { traceAt("事件循环第一轮"); });
    traceAt("进入事件循环");
    return app.exec();
}
