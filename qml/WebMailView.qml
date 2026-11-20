import QtQuick
import QtWebEngine

// HTML 邮件正文的 WebEngine 渲染器：完整 CSS / 表格 / 远程图片。
// 使用一次性 profile；邮件脚本已在清洗阶段移除，JS 仅用于测量正文高度。
Item {
    id: root

    property string html: ""
    property string sourceUrl: ""
    property var theme
    // 长回复/长引用可能有几万像素高，不能把整个文档高度都塞进 WebEngine
    // surface（Chromium 会在 >16k 时丢内容甚至崩溃）；超过这个高度就让
    // WebEngine 内部滚动，外层只滚动到附件/按钮。
    property int maxViewportHeight: 600
    property real scrollY: 0
    readonly property real maxScroll: Math.max(0, contentHeight - height)
    property var outerScroller: null
    property real contentHeight: 140
    property bool loading: false
    property bool failed: false

    implicitHeight: Math.min(contentHeight, maxViewportHeight)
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
        height: Math.max(80, Math.min(root.contentHeight, root.maxViewportHeight))
        profile: mailProfile
        backgroundColor: "#ffffff"

        settings.javascriptEnabled: true
        settings.autoLoadImages: true
        settings.pluginsEnabled: false
        settings.localStorageEnabled: false
        settings.webGLEnabled: false
        settings.javascriptCanOpenWindows: false
        settings.hyperlinkAuditingEnabled: false
        // 大 HTML 通过 file:// 临时文件加载，允许页面里的远程图片。
        settings.localContentCanAccessRemoteUrls: true

        onScrollPositionChanged: root.scrollY = scrollPosition.y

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
        // 只有正文完全放得进 WebEngine 时才把滚轮转给外层；长正文让 WebEngine
        // 自己滚，避免同时抢走外层滚动。
        visible: root.contentHeight <= root.height + 1
        onWheel: function(wheel) {
            if (!root.outerScroller || wheel.angleDelta.y === 0)
                return
            const maxY = Math.max(0, root.outerScroller.contentHeight - root.outerScroller.height)
            const step = wheel.angleDelta.y * 0.7
            root.outerScroller.contentY = Math.max(0, Math.min(maxY, root.outerScroller.contentY - step))
            wheel.accepted = true
        }
    }

    // WebEngine 内部滚动没有可见滚动条；在正文右侧画一条可拖动的细滚动条。
    Rectangle {
        id: scrollTrack
        visible: root.contentHeight > root.height + 1
        x: root.width - 8
        y: 4
        width: 6
        height: root.height - 8
        radius: 3
        color: "#EEF1F6"

        Rectangle {
            id: scrollThumb
            width: 6
            radius: 3
            color: "#C9D3E3"
            height: Math.max(30, scrollTrack.height * Math.min(1, root.height / root.contentHeight))
            y: Math.max(0, Math.min(scrollTrack.height - height,
                    root.scrollY / Math.max(1, root.maxScroll) * (scrollTrack.height - height)))
        }

        MouseArea {
            anchors.fill: parent
            onPressed: function(mouse) {
                root.scrollToPosition(mouse.y - scrollThumb.height / 2)
            }
            onPositionChanged: function(mouse) {
                if (pressed)
                    root.scrollToPosition(mouse.y - scrollThumb.height / 2)
            }
        }
    }

    function scrollToPosition(thumbY) {
        const range = Math.max(0, scrollTrack.height - scrollThumb.height)
        const ratio = range > 0 ? Math.max(0, Math.min(1, thumbY / range)) : 0
        const target = ratio * Math.max(0, contentHeight - height)
        view.runJavaScript("window.scrollTo(0," + target + ")")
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
        const base = "<style>" + app.webBaseCss + "</style>"
        const lower = source.toLowerCase()
        if (lower.indexOf("<html") >= 0)
            return base + source
        return "<!doctype html><html><head><meta charset=\"utf-8\"></head><body>"
            + base + source + "</body></html>"
    }

    function reload() {
        contentHeight = 140
        scrollY = 0
        measureTicks = 0
        if (sourceUrl.length > 0) {
            view.url = sourceUrl
        } else if (html.length > 0) {
            view.loadHtml(composeDocument(html), "about:blank")
        } else {
            view.loadHtml("", "about:blank")
            return
        }
        measureTimer.restart()
    }

    // 选中邮件时 html / sourceUrl 可能分两次更新，合并到事件循环末尾只加载一次。
    Timer {
        id: reloadTimer
        interval: 0
        onTriggered: root.reload()
    }

    onHtmlChanged: reloadTimer.restart()
    onSourceUrlChanged: reloadTimer.restart()
}
