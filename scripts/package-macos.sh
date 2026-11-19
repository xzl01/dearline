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
ZIP="$DIST/Dearline-${VERSION}-macOS-arm64.zip"

if [[ ! -x "$QT_PREFIX/bin/macdeployqt" ]]; then
    echo "找不到 Qt: $QT_PREFIX" >&2
    echo "请设置 QT_PREFIX 指向 Qt 6.12 macOS 目录" >&2
    exit 1
fi

cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$QT_PREFIX"
cmake --build "$BUILD_DIR" -j"${JOBS:-8}"

# 部署 Qt frameworks / Cocoa 插件。QML 模块单独复制，避免 macdeployqt
# 的 qmlimportscanner 在大型 Qt QML 目录上长时间扫描。
"$QT_PREFIX/bin/macdeployqt" "$APP" -always-overwrite

rm -rf "$APP/Contents/Resources/qml"
mkdir -p "$APP/Contents/Resources/qml"
for module in QtQuick QtQml Qt; do
    if [[ -d "$QT_PREFIX/qml/$module" ]]; then
        ditto "$QT_PREFIX/qml/$module" "$APP/Contents/Resources/qml/$module"
    fi
done

# 只保留实际使用的 SQL 驱动，避免把未安装的 ODBC/Postgres 依赖带进包。
rm -f "$APP/Contents/PlugIns/sqldrivers/libqsqlodbc.dylib" \
      "$APP/Contents/PlugIns/sqldrivers/libqsqlpsql.dylib" \
      "$APP/Contents/PlugIns/sqldrivers/libqsqlmimer.dylib"

xattr -cr "$APP" 2>/dev/null || true
codesign --force --deep --sign - "$APP"

mkdir -p "$DIST"
rm -f "$ZIP"
ditto -c -k --sequesterRsrc --keepParent "$APP" "$ZIP"
echo "已生成 $ZIP"
echo "校验: shasum -a 256 $ZIP"
