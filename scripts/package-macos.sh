#!/usr/bin/env bash
# 构建并打包 macOS 版本（Apple Silicon，ad-hoc 签名）。
# 用法: QT_PREFIX=/path/to/Qt/6.12.0/macos scripts/package-macos.sh
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
QT_PREFIX="${QT_PREFIX:-$ROOT/.qt-6.12/6.12.0/macos}"
BUILD_DIR="${BUILD_DIR:-$ROOT/build-mac}"
APP="$BUILD_DIR/Dearline.app"
VERSION="0.1.0"
DIST="$ROOT/dist"

if [[ ! -x "$QT_PREFIX/bin/macdeployqt" ]]; then
    echo "找不到 Qt: $QT_PREFIX" >&2
    echo "请设置 QT_PREFIX 指向 Qt 6.12 macOS 目录" >&2
    exit 1
fi

# 构建标记：git 短哈希 + 构建时间。写进包内 build-info.txt，也用于文件名，
# 这样即使 Finder 的时间戳不可信，也能一眼看出是哪次构建。
HASH="$(git -C "$ROOT" rev-parse --short HEAD 2>/dev/null || echo sync)"
STAMP="$HASH · $(date '+%m-%d %H:%M')"
ZIP="$DIST/Dearline-${VERSION}-macOS-arm64-${HASH}.zip"
LATEST_ZIP="$DIST/Dearline-${VERSION}-macOS-arm64.zip"

cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$QT_PREFIX" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=14.4 -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build "$BUILD_DIR" -j"${JOBS:-8}"

# 清理上一次的签名，避免 macdeployqt 在校验旧签名时中断。
find "$APP/Contents" -name _CodeSignature -type d -prune -exec rm -rf {} + 2>/dev/null || true
codesign --remove-signature "$APP" 2>/dev/null || true

# 部署 Qt frameworks；插件与 QML 手动复制。避免 macdeployqt 扫描
# 大量 QML / 可选 SQL 插件时长时间阻塞。
"$QT_PREFIX/bin/macdeployqt" "$APP" -always-overwrite -no-plugins -no-strip

mkdir -p "$APP/Contents/PlugIns/platforms" "$APP/Contents/PlugIns/imageformats" \
         "$APP/Contents/PlugIns/sqldrivers" "$APP/Contents/PlugIns/tls" \
         "$APP/Contents/PlugIns/networkinformation"
for plugin in \
    "platforms/libqcocoa.dylib" "platforms/libqminimal.dylib" "platforms/libqoffscreen.dylib" \
    "imageformats/libqgif.dylib" "imageformats/libqico.dylib" "imageformats/libqjpeg.dylib" \
    "sqldrivers/libqsqlite.dylib" \
    "tls/libqcertonlybackend.dylib" "tls/libqopensslbackend.dylib" \
    "tls/libqsecuretransportbackend.dylib" \
    "networkinformation/libqapplenetworkinformation.dylib"; do
    src="$QT_PREFIX/plugins/$plugin"
    if [[ -f "$src" ]]; then
        mkdir -p "$APP/Contents/PlugIns/$(dirname "$plugin")"
        ditto "$src" "$APP/Contents/PlugIns/$plugin"
    fi
done

rm -rf "$APP/Contents/Resources/qml"
mkdir -p "$APP/Contents/Resources/qml"
for module in QtQuick QtQml Qt; do
    if [[ -d "$QT_PREFIX/qml/$module" ]]; then
        ditto "$QT_PREFIX/qml/$module" "$APP/Contents/Resources/qml/$module"
    fi
done
# 内嵌 WebEngine 时需要 QtWebEngine QML 模块；仅在主程序确实链接了 WebEngine 时复制。
if otool -L "$APP/Contents/MacOS/Dearline" | grep -q 'QtWebEngineQuick'; then
    if [[ -d "$QT_PREFIX/qml/QtWebEngine" ]]; then
        ditto "$QT_PREFIX/qml/QtWebEngine" "$APP/Contents/Resources/qml/QtWebEngine"
    else
        echo "主程序链接了 WebEngine，但 Qt 前缀里没有 qml/QtWebEngine" >&2
        exit 1
    fi
fi


# QML 模块复制完成后需要再跑一次 macdeployqt：
# Contents/Resources/qml 里的插件 dylib 依赖 QtQuickControls2Impl / QtQuickDialogs2 等
# framework，第一次部署时这些 QML 文件还没拷进去，macdeployqt 扫不到。
find "$APP/Contents" -name _CodeSignature -type d -prune -exec rm -rf {} + 2>/dev/null || true
codesign --remove-signature "$APP" 2>/dev/null || true
"$QT_PREFIX/bin/macdeployqt" "$APP" -always-overwrite -no-plugins -no-strip

# 兼容旧版 Qt/部署工具的查找路径：部分运行时找 Contents/qml。
# 用相对符号链接指到真正的模块目录，不增加包体。
rm -rf "$APP/Contents/qml"
ln -s Resources/qml "$APP/Contents/qml"

# 精简分发包：官方 Qt 是 universal（x86_64+arm64）且带有全部控件样式，
# 直接打包会到 170MB+。只留 arm64，并删除未使用的 QML 模块/framework。
"$ROOT/scripts/prune-macos-bundle.sh" "$APP" arm64

# 交付下限与 Qt 框架保持一致。构建机 SDK 很新时，如果不显式指定部署目标，
# 主程序会带一个极高的 minos，导致旧系统直接拒启。
EXPECTED_MINOS="14.4"
ACTUAL_MINOS="$(otool -l "$APP/Contents/MacOS/Dearline" | awk '/minos/{print $2; exit}')"
if [[ "$ACTUAL_MINOS" != "$EXPECTED_MINOS" ]]; then
    echo "主程序 minos=$ACTUAL_MINOS，期望 $EXPECTED_MINOS，拒绝打包" >&2
    exit 1
fi
echo "主程序 macOS 下限: $ACTUAL_MINOS"

# 包内构建信息：解压后可以直接 cat 这个文件确认版本。
printf '见信 Dearline %s\n构建: %s\n架构: arm64\n' "$VERSION" "$STAMP" \
    > "$APP/Contents/Resources/build-info.txt"

xattr -cr "$APP" 2>/dev/null || true
# Qt WebEngine/Chromium 需要 JIT 相关 entitlement；ad-hoc 签名同样适用。
codesign --force --deep --sign - --entitlements "$ROOT/assets/dearline.entitlements" "$APP"
if ! codesign --verify --deep --strict "$APP" >/dev/null 2>&1; then
    echo "分发包签名校验失败（codesign --verify --deep --strict）" >&2
    exit 1
fi
echo "分发包签名: codesign --verify --deep --strict 通过"

# 分发包验收：完全清空环境（不带 Qt 开发变量），直接运行安装包内的 app。
# 1) QML 能从包内找到并渲染；2) TLS 后端可用。
VERIFY_HOME="$(mktemp -d)"
VERIFY_DATA="$(mktemp -d)"
VERIFY_LOG="$(mktemp)"
SSL_LOG="$(mktemp)"
cleanup_verify() { rm -rf "$VERIFY_HOME" "$VERIFY_DATA" "$VERIFY_LOG" "$SSL_LOG"; }
trap cleanup_verify EXIT

if ! env -i HOME="$VERIFY_HOME" TMPDIR=/tmp PATH=/usr/bin:/bin \
        "$APP/Contents/MacOS/Dearline" -platform offscreen \
        --data-dir "$VERIFY_DATA" --demo --self-check --no-agent >"$VERIFY_LOG" 2>&1; then
    echo "分发包启动自检失败：" >&2
    tail -30 "$VERIFY_LOG" >&2
    exit 1
fi
if ! grep -q '\[self-check\] PASS' "$VERIFY_LOG"; then
    echo "分发包界面自检未通过：" >&2
    grep '\[self-check\]' "$VERIFY_LOG" >&2 || true
    exit 1
fi
if [[ ! -d "$APP/Contents/qml/QtQuick/Controls" ]]; then
    echo "分发包缺少 QML 模块: Contents/qml/QtQuick/Controls" >&2
    exit 1
fi
if ! env -i HOME="$VERIFY_HOME" TMPDIR=/tmp PATH=/usr/bin:/bin \
        "$APP/Contents/MacOS/Dearline" -platform offscreen --ssl-check >"$SSL_LOG" 2>&1; then
    echo "分发包 TLS 后端检查失败：" >&2
    cat "$SSL_LOG" >&2
    exit 1
fi
grep -q '^ssl=1' "$SSL_LOG" || { echo "分发包内 QSslSocket::supportsSsl() 为 false：" >&2; cat "$SSL_LOG" >&2; exit 1; }
echo "分发包验收: QML 自检通过，TLS 可用（$(grep '^backends=' "$SSL_LOG")）"

# Finder 显示的“修改日期”取 bundle 目录时间：签名后刷新成构建时间。
# 必须在打 zip 之前完成，否则解压出来的还是旧时间。
touch "$APP"

mkdir -p "$DIST"
rm -f "$ZIP" "$LATEST_ZIP"
ditto -c -k --sequesterRsrc --keepParent "$APP" "$ZIP"
cp "$ZIP" "$LATEST_ZIP"

# 同时在 dist/ 放一份可直接双击的 .app（每次覆盖，避免留下旧构建）。
rm -rf "$DIST/Dearline.app"
ditto "$APP" "$DIST/Dearline.app"
touch "$DIST/Dearline.app"

# 安装包（可选）：pkgbuild 会把 App 装到 /Applications，双击即可安装。
# pkgbuild 在沙箱里不能直接写工作区，先打到临时目录再拷进 dist。
PKG="$DIST/Dearline-${VERSION}-macOS-arm64-${HASH}.pkg"
if command -v pkgbuild >/dev/null 2>&1; then
    STAGE="$(mktemp -d)"
    OUTDIR="$(mktemp -d)"
    mkdir -p "$STAGE/Applications"
    ditto "$APP" "$STAGE/Applications/Dearline.app"
    pkgbuild --root "$STAGE" --identifier app.dearline.client --version "$VERSION" \
             --install-location / "$OUTDIR/Dearline.pkg" >/dev/null
    cp "$OUTDIR/Dearline.pkg" "$PKG"
    cp "$PKG" "$DIST/Dearline-${VERSION}-macOS-arm64.pkg"
    rm -rf "$STAGE" "$OUTDIR"
fi

echo "构建标记: $STAMP"
echo "已生成 ${ZIP}（同时复制为 $(basename "${LATEST_ZIP}")）"
echo "校验: shasum -a 256 $ZIP"
