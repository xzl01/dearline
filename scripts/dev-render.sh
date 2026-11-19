#!/usr/bin/env bash
# 在 dev233 上离屏渲染见信界面，用于视觉回归。
# 截图需要演示邮件，所以固定带 --demo；应用本身默认是空邮箱。
# 用法: scripts/dev-render.sh [输出路径] [状态: main|todo|todo-dialog|accounts|account-dialog|mail-settings|confirm-trash|compose|compose-warning|compose-attachment|settings|agent|reply|search|threaded|labels|source|draft]
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${DEARLINE_BUILD_DIR:-$ROOT/build}"
OUT="${1:-/tmp/dearline.png}"
STATE="${2:-main}"
SCALE="${DEARLINE_SCALE:-1}"

cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release >&2
cmake --build "$BUILD_DIR" -j"$(nproc)" >&2

DATA_DIR="$(mktemp -d /tmp/dearline-shot-XXXXXX)"
trap 'rm -rf "$DATA_DIR"' EXIT

QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
  "$BUILD_DIR/dearline" \
  --data-dir "$DATA_DIR" \
  --demo \
  --qml-dir "$ROOT/qml" \
  --size 1750x899 \
  --state "$STATE" \
  --screenshot-scale "$SCALE" \
  --screenshot "$OUT" \
  --no-agent

echo "已生成 $OUT"
