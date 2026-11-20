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
    -DCMAKE_PREFIX_PATH="$QT_PREFIX"
cmake --build "$BUILD_DIR" -j"${JOBS:-8}"

# 清理上一次的签名，避免 macdeployqt 在校验旧签名时中断。
find "$APP/Contents" -name _CodeSignature -type d -prune -exec rm -rf {} + 2>/dev/null || true
codesign --remove-signature "$APP" 2>/dev/null || true

# 部署 Qt frameworks；插件与 QML 手动复制。避免 macdeployqt 扫描
# 大量 QML / 可选 SQL 插件时长时间阻塞。
"$QT_PREFIX/bin/macdeployqt" "$APP" -always-overwrite -no-plugins -no-strip

mkdir -p "$APP/Contents/PlugIns/platforms" "$APP/Contents/PlugIns/imageformats" \
         "$APP/Contents/PlugIns/sqldrivers"
for plugin in \
    "platforms/libqcocoa.dylib" "platforms/libqminimal.dylib" "platforms/libqoffscreen.dylib" \
    "imageformats/libqgif.dylib" "imageformats/libqico.dylib" "imageformats/libqjpeg.dylib" \
    "sqldrivers/libqsqlite.dylib"; do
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


# QML 模块复制完成后需要再跑一次 macdeployqt：
# Contents/Resources/qml 里的插件 dylib 依赖 QtQuickControls2Impl / QtQuickDialogs2 等
# framework，第一次部署时这些 QML 文件还没拷进去，macdeployqt 扫不到。
find "$APP/Contents" -name _CodeSignature -type d -prune -exec rm -rf {} + 2>/dev/null || true
codesign --remove-signature "$APP" 2>/dev/null || true
"$QT_PREFIX/bin/macdeployqt" "$APP" -always-overwrite -no-plugins -no-strip

# 包内构建信息：解压后可以直接 cat 这个文件确认版本。
printf '见信 Dearline %s\n构建: %s\n架构: arm64\n' "$VERSION" "$STAMP" \
    > "$APP/Contents/Resources/build-info.txt"

xattr -cr "$APP" 2>/dev/null || true
codesign --force --deep --sign - "$APP"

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
