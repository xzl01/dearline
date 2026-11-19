#!/usr/bin/env bash
# 演示 Agent 能力。需要见信已在运行（带 agent socket）。
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CLI="${DEARLINE_CLI:-$ROOT/build/dearline-cli}"

"$CLI" status
echo "--- 收件箱（前 5 封）"
"$CLI" list --folder inbox --limit 5
echo "--- 读取第一封"
"$CLI" read m-1001 --json | head -30
echo "--- 在界面中打开、切到 Agent 面板"
"$CLI" select m-1001
"$CLI" rpc ui.agentPanel '{"open":true}'
echo "--- 归档并撤销"
"$CLI" archive m-1014
"$CLI" activity --count 3
"$CLI" undo
echo "--- 截图"
"$CLI" rpc ui.screenshot '{"path":"/tmp/dearline-agent.png"}'
echo "完成：/tmp/dearline-agent.png"
