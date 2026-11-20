import QtQuick
import QtWebEngine

// HTML 邮件正文的 WebEngine 渲染器：完整 CSS / 表格 / 远程图片。
// 使用一次性 profile；邮件脚本已在清洗阶段移除，JS 仅用于测量正文高度。
Item {
    id: root

    property string html: ""
    property var theme
    property var outerScroller: null
    property real contentHeight: 140
    property bool loading: false
    property bool failed: false

    implicitHeight: contentHeight
    clip: true

    WebEngineProfile {
        id: mailProfile
        storageName: ""
        httpCacheType: WebEngineProfile.MemoryHttpCache
        persistentCookiesPolicy: WebEngineProfile.NoPersistentCookies
    }

    WebEngineView {
        id: view
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: Math.max(80, root.contentHeight)
        profile: mailProfile
        backgroundColor: "#ffffff"

        settings.javascriptEnabled: true
        settings.autoLoadImages: true
        settings.pluginsEnabled: false
        settings.localStorageEnabled: false
        settings.webGLEnabled: false
        settings.javascriptCanOpenWindows: false
        settings.hyperlinkAuditingEnabled: false

        onLoadingChanged: function(info) {
            root.loading = info.status === WebEngineView.LoadStartedStatus
            root.failed = info.status === WebEngineView.LoadFailedStatus
            if (info.status === WebEngineView.LoadSucceededStatus) {
                measureTicks = 0
                measure()
                measureTimer.restart()
            }
        }

        function measure() {
            // 用 body/documentElement 的 rect 而不是 scrollHeight：scrollHeight 在
            // 某些邮件 CSS（body height:100%）下会跟着 viewport 变大，形成
            // “测量 → 改高 → 再测量”的无限抖动。
            runJavaScript("(function(){var b=document.body,d=document.documentElement;" +
                          "var h=Math.max(b?b.getBoundingClientRect().height:0,d?d.getBoundingClientRect().height:0);" +
                          "return Math.ceil(h);})()", function(result) {
                const next = Math.ceil(Number(result) || 0)
                if (next > 80 && Math.abs(next - root.contentHeight) > 1)
                    root.contentHeight = next
            })
        }

        // 邮件里的链接一律交给系统浏览器；不允许把阅读区导航走。
        onNavigationRequested: function(request) {
            if (request.navigationType === WebEngineView.LinkClickedNavigation) {
                request.action = WebEngineView.IgnoreRequest
                app.openLink(request.url)
            } else if (request.navigationType === WebEngineView.RedirectNavigation
                       || request.navigationType === WebEngineView.FormSubmittedNavigation) {
                request.action = WebEngineView.IgnoreRequest
            }
        }

        onNewWindowRequested: function(request) {
            request.action = WebEngineView.IgnoreRequest
            if (request.requestedUrl.toString().length > 0)
                app.openLink(request.requestedUrl)
        }
    }

    // WebEngine 铺满正文高度时内部没有可滚区域，滚轮会停在 Chromium 里。
    // 这层只接管 wheel（不接受任何鼠标按键），把滚动转给外层 Flickable；
    // 点击、选中、链接仍然落到下面的 WebEngine 上。
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.NoButton
        onWheel: function(wheel) {
            if (!root.outerScroller || wheel.angleDelta.y === 0)
                return
            const maxY = Math.max(0, root.outerScroller.contentHeight - root.outerScroller.height)
            const step = wheel.angleDelta.y * 0.7
            root.outerScroller.contentY = Math.max(0, Math.min(maxY, root.outerScroller.contentY - step))
            wheel.accepted = true
        }
    }

    property int measureTicks: 0

    Timer {
        id: measureTimer
        interval: 600
        repeat: true
        running: false
        onTriggered: {
            view.measure()
            root.measureTicks += 1
            if (root.measureTicks >= 6)
                measureTimer.stop()
        }
    }

    Text {
        anchors.centerIn: parent
        visible: root.loading && root.contentHeight < 200
        text: "正在渲染 HTML…"
        color: root.theme ? root.theme.textMuted : "#7C8494"
        font.pixelSize: 13
    }

    function composeDocument(source) {
        const base = "<style>"
            + "html,body{margin:0;padding:0;background:#fff;height:auto!important;min-height:0!important;}"
            + "body{font-family:-apple-system,BlinkMacSystemFont,'PingFang SC','Noto Sans CJK SC',sans-serif;"
            + "font-size:20px;line-height:1.5;color:#14181F;overflow-wrap:anywhere;}"
            + "img{max-width:100%;height:auto;}"
            + "table{max-width:100%;border-collapse:collapse;}"
            + "pre,code{font-family:Menlo,Consolas,'DejaVu Sans Mono',monospace;white-space:pre-wrap;}"
            + "a{color:#2563EB;}"
            + "::-webkit-scrollbar{display:none;}"
            + "</style>"
        const lower = source.toLowerCase()
        if (lower.indexOf("<html") >= 0)
            return base + source
        return "<!doctype html><html><head><meta charset=\"utf-8\"></head><body>"
            + base + source + "</body></html>"
    }

    onHtmlChanged: {
        if (html.length === 0) {
            view.loadHtml("", "about:blank")
            contentHeight = 140
            return
        }
        contentHeight = 140
        measureTicks = 0
        view.loadHtml(composeDocument(html), "about:blank")
        measureTimer.restart()
    }
}
