#!/usr/bin/env python3
"""本地 IMAP/SMTP 假服务器 + 见信客户端应用级端到端测试。

只用标准库：起两个只实现最小协议子集的本地服务器，然后通过 Agent API
让真实的应用连上去收信、发信，验证 配置 -> 同步 -> 入库 -> 读取 -> 发件 整条链路。

用法:
    scripts/e2e-local.py                 # 默认用 build-mac12（macOS）或 build（Linux）
    scripts/e2e-local.py --build-dir build-warn
    scripts/e2e-local.py --app /path/to/Dearline --cli /path/to/dearline-cli
"""

import argparse
import base64
import json
import os
import shutil
import socket
import socketserver
import subprocess
import sys
import tempfile
import threading
import time
from email import policy
from email.parser import BytesParser

FAILS = []


def ok(name, detail=""):
    print(f"[e2e] PASS {name}{(' — ' + detail) if detail else ''}")


def fail(name, detail=""):
    FAILS.append(name)
    print(f"[e2e] FAIL {name}{(' — ' + detail) if detail else ''}")


# ---------------------------------------------------------------- 测试邮件
def build_raw(subject, from_addr, body, message_id, seen, extra_headers=None):
    body_b64 = base64.b64encode(body.encode("utf-8")).decode("ascii")
    wrapped = "\r\n".join(body_b64[i:i + 76] for i in range(0, len(body_b64), 76))
    headers = [
        f"From: =?UTF-8?B?{base64.b64encode(from_addr[1].encode()).decode()}?= <{from_addr[0]}>",
        "To: test@example.com",
        f"Subject: =?UTF-8?B?{base64.b64encode(subject.encode()).decode()}?=",
        "Date: Thu, 20 Nov 2026 06:00:00 +0000",
        f"Message-ID: <{message_id}>",
    ]
    headers.extend(extra_headers or [])
    headers += [
        "MIME-Version: 1.0",
        'Content-Type: text/plain; charset="UTF-8"',
        "Content-Transfer-Encoding: base64",
        "",
        wrapped,
        "",
    ]
    return "\r\n".join(headers).encode("utf-8")


MAILS = [
    {
        "uid": 1,
        "flags": [r"\Seen"],
        "raw": build_raw("本地 E2E 测试邮件", ("sender@example.com", "测试发件人"),
                         "你好，这是本地假 IMAP 服务器上的第一封邮件。", "e2e-1@example.com", True,
                         extra_headers=[
                             "Reply-To: e2e-list@vger.kernel.org",
                             "List-Id: <e2e.vger.kernel.org>",
                             "List-Post: <mailto:e2e-list@vger.kernel.org>",
                             "Cc: =?UTF-8?B?" + base64.b64encode("列表维护者".encode()).decode()
                             + "?= <maint@example.com>",
                         ]),
    },
    {
        "uid": 2,
        "flags": [],
        "raw": build_raw("未读的 E2E 邮件", ("unread@example.com", "未读发件人"),
                         "第二封邮件保持未读，用来验证 FLAGS 解析。", "e2e-2@example.com", False),
    },
]


def build_html_raw(subject, html_body):
    body_b64 = base64.b64encode(html_body.encode("utf-8")).decode("ascii")
    wrapped = "\r\n".join(body_b64[i:i + 76] for i in range(0, len(body_b64), 76))
    headers = [
        "From: =?UTF-8?B?" + base64.b64encode("HTML 发件人".encode()).decode() + "?= <html@example.com>",
        "To: test@example.com",
        f"Subject: =?UTF-8?B?{base64.b64encode(subject.encode()).decode()}?=",
        "Date: Thu, 20 Nov 2026 06:00:00 +0000",
        "Message-ID: <html-1@example.com>",
        "MIME-Version: 1.0",
        'Content-Type: text/html; charset="UTF-8"',
        "Content-Transfer-Encoding: base64",
        "",
        wrapped,
        "",
    ]
    return "\r\n".join(headers).encode("utf-8")


HTML_MAILS = [
    {
        "uid": 1,
        "flags": [r"\Seen"],
        "raw": build_html_raw(
            "HTML 格式邮件",
            "<html><body><h2>评审安排</h2>"
            "<p>本周五 <b>14:30</b> 进行设计评审，请提前看附件材料。</p>"
            "<ul><li>议程一：视觉稿</li><li>议程二：交互走查</li></ul>"
            "<script>alert('x')</script>"
            "<p><a href=\"https://example.com/agenda\">议程链接</a></p>"
            "</body></html>"),
    },
]


# ---------------------------------------------------------------- IMAP 假服务器
class ImapHandler(socketserver.StreamRequestHandler):
    def reply(self, data):
        self.wfile.write(data if isinstance(data, bytes) else data.encode())
        self.wfile.flush()

    def finish(self):
        state = self.server.state
        state["active"] = max(0, int(state.get("active", 1)) - 1)
        super().finish()

    def handle(self):
        state = self.server.state
        # 记录登录次数与并发连接数，用来验证多账户是按顺序收的。
        state["logins"] = int(state.get("logins", 0))
        state["active"] = int(state.get("active", 0)) + 1
        state["max_active"] = max(int(state.get("max_active", 0)), state["active"])
        self.reply("* OK [CAPABILITY IMAP4rev1] fake imap ready\r\n")
        selected = False
        while True:
            line = self.rfile.readline()
            if not line:
                return
            text = line.decode("utf-8", "replace").rstrip("\r\n")
            if not text:
                continue
            state["commands"].append(text)
            parts = text.split(" ", 2)
            tag = parts[0]
            cmd = parts[1].upper() if len(parts) > 1 else ""
            rest = parts[2] if len(parts) > 2 else ""
            if cmd == "CAPABILITY":
                self.reply(f"* CAPABILITY IMAP4rev1 AUTH=PLAIN\r\n{tag} OK CAPABILITY completed\r\n")
            elif cmd in ("LOGIN", "AUTHENTICATE"):
                state["logins"] = int(state.get("logins", 0)) + 1
                self.reply(f"{tag} OK LOGIN completed\r\n")
            elif cmd in ("SELECT", "EXAMINE"):
                selected = True
                boxes = self.server.state["mailboxes"]
                self.reply(f"* {len(boxes)} EXISTS\r\n* 0 RECENT\r\n")
                self.reply("* OK [UIDVALIDITY 1] UIDs valid\r\n")
                self.reply("* OK [UIDNEXT 3] Predicted next UID\r\n")
                self.reply(f"{tag} OK [READ-WRITE] SELECT completed\r\n")
            elif cmd == "LIST":
                self.reply('* LIST (\\HasNoChildren \\Sent) "/" "Sent"\r\n')
                self.reply(f"{tag} OK LIST completed\r\n")
            elif cmd == "APPEND":
                # RFC 9051 同步 literal：先回 continuation，再收整封 MIME 正文。
                literal = 0
                if "{" in rest:
                    try:
                        literal = int(rest.rsplit("{", 1)[1].split("}", 1)[0])
                    except ValueError:
                        literal = 0
                folder = rest.split(" ", 1)[0].strip('"')
                self.reply("+ Ready for literal data\r\n")
                payload = self.rfile.read(literal + 2) if literal > 0 else b""
                if payload.endswith(b"\r\n"):
                    payload = payload[:-2]
                state.setdefault("appends", []).append((folder, payload))
                self.reply(f"{tag} OK APPEND completed\r\n")
            elif cmd == "UID":
                sub, _, args = rest.partition(" ")
                sub = sub.upper()
                boxes = self.server.state["mailboxes"]
                if sub == "SEARCH":
                    uids = " ".join(str(m["uid"]) for m in boxes)
                    self.reply(f"* SEARCH {uids}\r\n{tag} OK SEARCH completed\r\n")
                elif sub == "FETCH":
                    wanted, _, attrs = args.partition(" ")
                    wanted = wanted.strip()
                    if wanted.isdigit():
                        targets = [int(wanted)]
                    elif ":" in wanted:
                        lo, hi = wanted.split(":", 1)
                        targets = [m["uid"] for m in boxes
                                   if m["uid"] >= int(lo) and (hi == "*" or m["uid"] <= int(hi))]
                    else:
                        targets = [int(x) for x in wanted.split(",") if x.strip().isdigit()]
                    for seq, mail in enumerate(boxes, start=1):
                        if mail["uid"] not in targets:
                            continue
                        flags = " ".join(mail["flags"])
                        raw = mail["raw"]
                        self.reply(
                            f"* {seq} FETCH (UID {mail['uid']} FLAGS ({flags}) "
                            f'INTERNALDATE "20-Nov-2026 06:00:00 +0000" '
                            f"BODY[] {{{len(raw)}}}\r\n")
                        self.wfile.write(raw)
                        self.reply("\r\n)\r\n")
                    self.reply(f"{tag} OK FETCH completed\r\n")
                elif sub == "STORE":
                    uid_txt, _, flag_args = args.partition(" ")
                    self.server.state["store"].append((uid_txt.strip(), flag_args.strip()))
                    self.reply(f"* 1 FETCH (UID {uid_txt.strip()} FLAGS (\\Seen))\r\n")
                    self.reply(f"{tag} OK STORE completed\r\n")
                else:
                    self.reply(f"{tag} BAD unsupported UID command\r\n")
            elif cmd == "NOOP":
                self.reply(f"{tag} OK NOOP completed\r\n")
            elif cmd == "LOGOUT":
                self.reply(f"* BYE fake imap logging out\r\n{tag} OK LOGOUT completed\r\n")
                return
            else:
                self.reply(f"{tag} BAD unsupported command {cmd}\r\n")


# ---------------------------------------------------------------- SMTP 假服务器
class SmtpHandler(socketserver.StreamRequestHandler):
    def reply(self, data):
        self.wfile.write(data if isinstance(data, bytes) else data.encode())
        self.wfile.flush()

    def handle(self):
        state = self.server.state
        self.reply("220 localhost ESMTP fake ready\r\n")
        while True:
            line = self.rfile.readline()
            if not line:
                return
            text = line.decode("utf-8", "replace").rstrip("\r\n")
            upper = text.upper()
            state["commands"].append(text)
            if upper.startswith("EHLO"):
                self.reply("250-localhost\r\n250-AUTH LOGIN PLAIN\r\n250 SIZE 10485760\r\n")
            elif upper.startswith("HELO"):
                self.reply("250 localhost\r\n")
            elif upper.startswith("AUTH LOGIN"):
                self.reply("334 VXNlcm5hbWU6\r\n")
                self.rfile.readline()
                self.reply("334 UGFzc3dvcmQ6\r\n")
                self.rfile.readline()
                if state.get("reject_auth"):
                    self.reply("535 5.7.8 Username and Password not accepted\r\n")
                else:
                    self.reply("235 2.7.0 Authentication successful\r\n")
            elif upper.startswith("AUTH PLAIN"):
                if " " not in text:
                    self.rfile.readline()
                if state.get("reject_auth"):
                    self.reply("535 5.7.8 Username and Password not accepted\r\n")
                else:
                    self.reply("235 2.7.0 Authentication successful\r\n")
            elif upper.startswith("MAIL FROM"):
                self.reply("250 2.1.0 Ok\r\n")
            elif upper.startswith("RCPT TO"):
                state["rcpt"].append(text)
                self.reply("250 2.1.5 Ok\r\n")
            elif upper.startswith("DATA"):
                self.reply("354 End data with <CR><LF>.<CR><LF>\r\n")
                buf = bytearray()
                while True:
                    chunk = self.rfile.readline()
                    if not chunk:
                        return
                    if chunk in (b".\r\n", b".\n"):
                        break
                    if chunk.startswith(b".."):
                        chunk = chunk[1:]
                    buf += chunk
                state["messages"].append(bytes(buf))
                self.reply("250 2.0.0 Ok: queued\r\n")
            elif upper.startswith("QUIT"):
                self.reply("221 2.0.0 Bye\r\n")
                return
            elif upper.startswith("RSET"):
                self.reply("250 2.0.0 Ok\r\n")
            else:
                self.reply("250 2.0.0 Ok\r\n")


class FakeServer(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True


def start_server(handler, state):
    server = FakeServer(("127.0.0.1", 0), handler)
    server.state = state
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server


# ---------------------------------------------------------------- Agent CLI
class Agent:
    def __init__(self, cli, env, runtime_dir):
        self.cli = cli
        self.env = env
        self.runtime_dir = runtime_dir
        self.agent_json = os.path.join(runtime_dir, "dearline", "agent.json")

    def wait_ready(self, timeout=40):
        deadline = time.time() + timeout
        while time.time() < deadline:
            if os.path.exists(self.agent_json):
                try:
                    with open(self.agent_json, "r", encoding="utf-8") as fh:
                        info = json.load(fh)
                    if info.get("socket"):
                        return info
                except (OSError, ValueError):
                    pass
            time.sleep(0.2)
        raise RuntimeError("agent.json 未就绪")

    def rpc(self, method, params=None, timeout=30):
        payload = json.dumps(params or {}, ensure_ascii=False)
        proc = subprocess.run([self.cli, "rpc", method, payload],
                              env=self.env, capture_output=True, text=True, timeout=timeout)
        out = proc.stdout.strip()
        if proc.returncode != 0:
            raise RuntimeError(f"RPC {method} 失败（{proc.returncode}）：{out or proc.stderr.strip()}")
        try:
            body = json.loads(out)
        except ValueError:
            raise RuntimeError(f"RPC {method} 返回非 JSON：{out[:300]}")
        if isinstance(body, dict) and body.get("result") is not None and "error" not in body:
            return body["result"]
        if isinstance(body, dict) and body.get("error"):
            raise RuntimeError(f"RPC {method} 错误：{body['error']}")
        return body


def wait_until(fn, timeout, interval=0.3):
    deadline = time.time() + timeout
    last = None
    while time.time() < deadline:
        last = fn()
        if last:
            return last
        time.sleep(interval)
    return last


# ---------------------------------------------------------------- 主流程
def check_html_mail(agent, imap_state, account_id):
    """HTML 邮件：bodyHtml 要能入库且已清洗；settings.set richText 可切换显示方式。"""
    agent.rpc("account.mailSync", {"id": account_id})
    wait_until(lambda: agent.rpc("ui.state").get("mailSyncing") is False, 30)

    listed = agent.rpc("mail.list", {"folder": "inbox"})
    mails = listed.get("mails") or []
    if len(mails) == 1:
        ok("收到 HTML 邮件", mails[0].get("subject", ""))
    else:
        fail("HTML 邮件数量", f"期望 1，实际 {len(mails)}")
        return

    detail = agent.rpc("mail.get", {"id": mails[0]["id"]})
    mail = detail.get("mail") or detail
    html = mail.get("bodyHtml") or ""
    body = mail.get("body") or ""
    if html:
        ok("bodyHtml 已入库", f"{len(html)} 字节")
    else:
        fail("bodyHtml 为空", json.dumps(detail, ensure_ascii=False)[:200])
    if "评审安排" in html and "<b>" in html:
        ok("HTML 排版标签保留")
    else:
        fail("HTML 内容", html[:200])
    if "script" not in html.lower() and "onclick" not in html.lower():
        ok("HTML 已清洗（无脚本）")
    else:
        fail("HTML 未清洗", html[:200])
    if "评审安排" in body and "<p>" not in body:
        ok("纯文本回退正文可用")
    else:
        fail("纯文本回退", body[:200])

    settings = agent.rpc("settings.get")
    state = agent.rpc("ui.state")
    if settings.get("richText") is True and state.get("mailRichText") is True:
        ok("默认按 HTML 排版显示")
    else:
        fail("默认排版", json.dumps({"settings": settings, "mailRichText": state.get("mailRichText")}, ensure_ascii=False)[:200])

    toggled = agent.rpc("settings.set", {"richText": False})
    if toggled.get("richText") is False and agent.rpc("ui.state").get("mailRichText") is False:
        ok("Agent 可切回纯文本")
    else:
        fail("richText 设置", json.dumps(toggled, ensure_ascii=False)[:200])
    agent.rpc("settings.set", {"richText": True})


def check_happy(agent, imap_state, smtp_state, account_id):
    """配置 → 收信 → 解析 → 已读回写 → 发信 → 已发送 全链路。"""
    agent.rpc("account.mailSync", {"id": account_id})
    wait_until(lambda: agent.rpc("ui.state").get("mailSyncing") is False, 30)
    state = agent.rpc("ui.state")
    if state.get("mailSyncing"):
        fail("IMAP 同步结束", "30 秒内仍未结束")
    else:
        ok("IMAP 同步结束")
    if not state.get("mailSyncError"):
        ok("同步成功时没有错误信息")
    else:
        fail("mailSyncError", str(state.get("mailSyncError")))

    listed = agent.rpc("mail.list", {"folder": "inbox"})
    mails = listed.get("mails") or listed.get("items") or []
    subjects = [m.get("subject", "") for m in mails]
    if len(mails) == 2:
        ok("收件箱收到 2 封", "、".join(subjects))
    else:
        fail("收件箱数量", f"期望 2，实际 {len(mails)}：{subjects}")
    if any("本地 E2E 测试邮件" in s for s in subjects) and any("未读的 E2E 邮件" in s for s in subjects):
        ok("主题 MIME 解码正确")
    else:
        fail("主题解码", str(subjects))

    unread = agent.rpc("mail.list", {"folder": "inbox", "unread": True})
    unread_mails = unread.get("mails") or []
    if len(unread_mails) == 1 and "未读" in unread_mails[0].get("subject", ""):
        ok("FLAGS 未读解析正确")
    else:
        fail("未读解析", f"未读 {len(unread_mails)} 封")

    unread_id = unread_mails[0]["id"] if unread_mails else None
    if unread_id:
        imap_state["store"].clear()
        agent.rpc("mail.markRead", {"ids": [unread_id], "read": True})
        stored = wait_until(lambda: imap_state["store"], 20)
        if stored and any("+FLAGS" in entry[1] for entry in stored):
            ok("已读状态回写服务器", str(stored[:2]))
        else:
            fail("已读回写", f"没有收到 UID STORE：{imap_state['store']}")

    # 星标也要回写到服务器
    star_mail_id = next((m["id"] for m in mails if "本地 E2E 测试邮件" in m.get("subject", "")), None)
    if star_mail_id:
        imap_state["store"].clear()
        agent.rpc("mail.star", {"ids": [star_mail_id], "starred": True})
        stored_star = wait_until(
            lambda: [entry for entry in imap_state["store"] if "Flagged" in entry[1]], 20)
        if stored_star:
            ok("星标回写服务器", str(stored_star[:2]))
        else:
            fail("星标回写", f"没有收到 Flagged STORE：{imap_state['store']}")

    read_id = next((m["id"] for m in mails if "本地 E2E 测试邮件" in m.get("subject", "")), None)
    got = agent.rpc("mail.get", {"id": read_id})
    body_text = json.dumps(got, ensure_ascii=False)
    if "第一封邮件" in body_text:
        ok("正文解码入库正确")
    else:
        fail("正文解码", body_text[:200])
    mail_obj = got.get("mail") or got
    avatar = str(mail_obj.get("avatar", ""))
    if 0 < len(avatar) <= 2:
        ok("发件人头像只显示缩写", avatar)
    else:
        fail("发件人头像", avatar)

    # 列表头解析 + 回复列表（List-Post）
    got_headers = agent.rpc("mail.get", {"id": read_id}).get("mail") or agent.rpc("mail.get", {"id": read_id})
    if "e2e.vger.kernel.org" in json.dumps(got_headers, ensure_ascii=False):
        ok("List-Id / List-Post / Reply-To 入库")
    else:
        fail("列表头", json.dumps(got_headers, ensure_ascii=False)[:200])
    list_reply = agent.rpc("mail.reply", {"id": read_id, "body": "列表回复", "list": True})
    list_reply_id = list_reply.get("id") if isinstance(list_reply, dict) else None
    if list_reply_id:
        reply_mail = agent.rpc("mail.get", {"id": list_reply_id})
        reply_mail = reply_mail.get("mail") or reply_mail
        reply_to = json.dumps(reply_mail.get("to"), ensure_ascii=False)
        if "e2e-list@vger.kernel.org" in reply_to:
            ok("回复列表发给 List-Post 地址")
        else:
            fail("回复列表目标", reply_to[:200])
    else:
        fail("回复列表", str(list_reply)[:200])
    # 回复全部要带上原邮件 Cc
    all_reply = agent.rpc("mail.reply", {"id": read_id, "body": "回复全部", "all": True})
    all_id = all_reply.get("id") if isinstance(all_reply, dict) else None
    if all_id:
        all_mail = agent.rpc("mail.get", {"id": all_id})
        all_mail = all_mail.get("mail") or all_mail
        if "maint@example.com" in json.dumps(all_mail.get("cc"), ensure_ascii=False):
            ok("回复全部保留 Cc")
        else:
            fail("回复全部 Cc", json.dumps(all_mail.get("cc"), ensure_ascii=False)[:200])
    else:
        fail("回复全部", str(all_reply)[:200])

    # 上面的回复会进入发件箱并真正投递：等发完并清空 SMTP 记录，再做主流程发信断言。
    wait_until(lambda: agent.rpc("ui.state").get("pendingOutbox") == 0, 25)
    smtp_state["messages"].clear()
    smtp_state["rcpt"].clear()

    sent = agent.rpc("mail.send", {"to": ["dest@example.com"],
                                   "subject": "E2E 发信测试",
                                   "body": "本地 SMTP 端到端测试正文。"})
    ok("mail.send 已入发件箱", str(sent.get("id", sent))[:60])

    captured = wait_until(lambda: smtp_state["messages"], 25)
    if captured:
        raw = captured[0]
        ok("SMTP 收到邮件", f"{len(raw)} 字节")
        if "dest@example.com" in " ".join(smtp_state["rcpt"]):
            ok("RCPT TO 正确")
        else:
            fail("RCPT TO", str(smtp_state["rcpt"]))
        parsed = BytesParser(policy=policy.default).parsebytes(raw)
        if parsed["Subject"] == "E2E 发信测试":
            ok("SMTP 主题编码正确")
        else:
            fail("SMTP 主题", str(parsed["Subject"]))
        if parsed["From"] and "test@example.com" in str(parsed["From"]):
            ok("SMTP 发件人正确")
        else:
            fail("SMTP 发件人", str(parsed["From"]))
        message_id = str(parsed["Message-ID"] or "")
        if message_id.endswith("@example.com>"):
            ok("Message-ID 使用账户域名", message_id)
        else:
            fail("Message-ID 域名", message_id)
        try:
            body = parsed.get_content()
        except Exception:  # noqa: BLE001
            body = ""
        if "本地 SMTP 端到端测试正文" in body:
            ok("SMTP 正文编码正确")
        else:
            fail("SMTP 正文", body[:120])
    else:
        fail("SMTP 收到邮件", "25 秒内没有收到")

    wait_until(lambda: agent.rpc("ui.state").get("pendingOutbox") == 0, 20)
    pending = agent.rpc("ui.state").get("pendingOutbox")
    if pending == 0:
        ok("发件箱已清空")
    else:
        fail("发件箱", f"仍有 {pending} 封待发")
    def find_sent_copy():
        for copy_folder, copy_raw in imap_state.get("appends", []):
            try:
                copy_subject = str(BytesParser(policy=policy.default)
                                   .parsebytes(copy_raw)["Subject"] or "")
            except Exception:  # noqa: BLE001
                continue
            if copy_subject == "E2E 发信测试":
                return copy_folder, copy_raw
        return None

    appended = wait_until(find_sent_copy, 20)
    if appended:
        folder, raw_copy = appended
        parsed_copy = BytesParser(policy=policy.default).parsebytes(raw_copy)
        copied_subject = str(parsed_copy["Subject"] or "")
        if copied_subject == "E2E 发信测试" and raw_copy:
            ok("Sent 副本 APPEND 成功", f"{folder} / {len(raw_copy)} 字节")
        else:
            fail("Sent 副本内容", f"{folder} / subject={copied_subject!r} / {len(raw_copy)} 字节")
        if any(" LIST" in cmd for cmd in imap_state["commands"]) and \
           any(" APPEND" in cmd for cmd in imap_state["commands"]):
            ok("APPEND 使用同步 literal 且服务器确认")
        else:
            fail("Sent APPEND", "没有看到 LIST/APPEND 命令")
    else:
        fail("Sent APPEND", "服务器没有收到完整 APPEND 正文")

    # HTML 格式发送：multipart/alternative 同时带纯文本与 HTML 两份正文
    smtp_state["messages"].clear()
    agent.rpc("mail.send", {"to": ["dest@example.com"], "subject": "HTML 格式发送测试",
                            "body": "第一段\n\n第二段", "html": True,
                            "cc": ["cc@example.com"]})
    captured_html = wait_until(lambda: smtp_state["messages"], 25)
    if captured_html:
        raw_html = captured_html[0]
        parsed_html = BytesParser(policy=policy.default).parsebytes(raw_html)
        types = [part.get_content_type() for part in parsed_html.walk()]
        text = raw_html.decode("utf-8", "ignore")
        if "multipart/alternative" in text and "text/plain" in types and "text/html" in types:
            ok("HTML 格式发送同时带纯文本与 HTML", str(types))
        else:
            fail("HTML 格式发送", str(types))
        html_part = next((p for p in parsed_html.walk() if p.get_content_type() == "text/html"), None)
        if html_part is not None and "<p>第一段</p>" in html_part.get_content():
            ok("HTML 正文段落正确")
        else:
            fail("HTML 正文", html_part.get_content()[:120] if html_part else "no html part")
    else:
        fail("HTML 格式发送", "25 秒内没有收到")
    if "cc@example.com" in " ".join(smtp_state["rcpt"]):
        ok("Cc 收件人进入 SMTP RCPT TO")
    else:
        fail("Cc RCPT", str(smtp_state["rcpt"]))
    wait_until(lambda: agent.rpc("ui.state").get("pendingOutbox") == 0, 20)

    sent_list = agent.rpc("mail.list", {"folder": "sent"})
    sent_mails = sent_list.get("mails") or []
    if any("E2E 发信测试" in m.get("subject", "") for m in sent_mails):
        ok("已发送文件夹里有这封信")
    else:
        fail("已发送文件夹", str([m.get("subject") for m in sent_mails]))

    print("[e2e] IMAP 命令序列：")
    for cmd in imap_state["commands"][:12]:
        print("        " + cmd)



def check_smtp_retry(agent, smtp_state):
    """SMTP 认证失败 → 界面标记发送失败 → 修复凭据后重试成功。"""
    smtp_state["reject_auth"] = True
    sent = agent.rpc("mail.send", {"to": ["dest@example.com"],
                                   "subject": "重试发送测试",
                                   "body": "第一次会被服务器拒绝。"})
    ok("mail.send 已入发件箱", str(sent.get("id", sent))[:60])

    wait_until(lambda: agent.rpc("ui.state").get("pendingOutbox") == 0, 25)
    state = agent.rpc("ui.state")
    if state.get("failedSends") == 1:
        ok("发送失败后 failedSends=1")
    else:
        fail("发送失败计数", json.dumps(state, ensure_ascii=False)[:200])

    sent_list = agent.rpc("mail.list", {"folder": "sent"})
    sent_mails = sent_list.get("mails") or []
    item = next((m for m in sent_mails if "重试发送测试" in m.get("subject", "")), None)
    if item and item.get("smtpStatus") == "failed" and "认证" in (item.get("smtpError") or ""):
        ok("失败邮件带状态与原因", str(item.get("smtpError"))[:40])
    else:
        fail("失败邮件状态", json.dumps(item or {}, ensure_ascii=False)[:200])

    smtp_state["reject_auth"] = False
    smtp_state["messages"].clear()
    retried = agent.rpc("mail.retrySend", {"id": (item or {}).get("id", "")})
    if retried.get("requeued") == 1:
        ok("重试重新入队")
    else:
        fail("重试入队", json.dumps(retried, ensure_ascii=False))

    captured = wait_until(lambda: smtp_state["messages"], 25)
    if captured:
        ok("重试后 SMTP 收到邮件", f"{len(captured[0])} 字节")
    else:
        fail("重试后 SMTP 收到邮件", "25 秒内没有收到")

    wait_until(lambda: agent.rpc("ui.state").get("failedSends") == 0, 20)
    if agent.rpc("ui.state").get("failedSends") == 0:
        ok("成功后 failedSends 归零")
    else:
        fail("成功后 failedSends", "没有归零")


def check_multi_auto(agent, imap_state, imap_port, first_account_id):
    """两个 IMAP 账户：一轮自动收信应该按顺序把两个账户都收完，且不并发。"""
    second = agent.rpc("account.create",
                       {"name": "第二个账户", "email": "second@example.com", "switch": False})
    second_id = second["id"]
    ok("创建第二个账户", second_id)
    agent.rpc("account.update", {"id": second_id,
                                 "imapHost": "127.0.0.1", "imapPort": imap_port,
                                 "imapSecurity": "none", "imapFolder": "INBOX",
                                 "username": "second@example.com", "password": "secret",
                                 "mailSyncEnabled": True})
    ok("第二个账户配置 IMAP")

    deadline = time.time() + 45
    counts = {}
    while time.time() < deadline:
        accounts = agent.rpc("account.list").get("accounts") or []
        counts = {a.get("id", ""): a.get("mailCount", 0) for a in accounts}
        if counts.get(first_account_id, 0) == 2 and counts.get(second_id, 0) == 2:
            break
        time.sleep(0.5)
    if counts.get(first_account_id, 0) == 2 and counts.get(second_id, 0) == 2:
        ok("两个账户都自动收完", f"机器计数 {counts}")
    else:
        fail("多账户自动收信", f"邮件数 {counts}")

    if int(imap_state.get("logins", 0)) >= 2:
        ok("两个账户各登录了一次", f"LOGIN {imap_state.get('logins')} 次")
    else:
        fail("账户登录次数", str(imap_state.get("logins")))
    if int(imap_state.get("max_active", 0)) <= 1:
        ok("收信按顺序执行，没有并发连接")
    else:
        fail("并发连接", f"max_active={imap_state.get('max_active')}")

    for label, account_id in (("第一", first_account_id), ("第二", second_id)):
        listed = agent.rpc("mail.list", {"folder": "inbox", "account": account_id})
        mails = listed.get("mails") or []
        subjects = [m.get("subject", "") for m in mails]
        if len(mails) == 2 and any("本地 E2E 测试邮件" in s for s in subjects):
            ok(f"{label}个账户收件箱内容正确")
        else:
            fail(f"{label}个账户收件箱", str(subjects))


def check_manual_all(agent, imap_state, imap_port, first_account_id):
    """关闭自动收信，手动「立即收信（全部账户）」应当按顺序把两个账户都收一遍。"""
    agent.rpc("settings.set", {"autoSync": False})
    ok("关闭自动收信")
    second = agent.rpc("account.create",
                       {"name": "第二个账户", "email": "second@example.com", "switch": False})
    second_id = second["id"]
    agent.rpc("account.update", {"id": second_id,
                                 "imapHost": "127.0.0.1", "imapPort": imap_port,
                                 "imapSecurity": "none", "imapFolder": "INBOX",
                                 "username": "second@example.com", "password": "secret",
                                 "mailSyncEnabled": True})
    ok("第二个账户配置 IMAP")

    started = agent.rpc("account.mailSyncAll", {})
    if started.get("syncing") is True:
        ok("手动全部收信已开始")
    else:
        fail("手动全部收信", json.dumps(started, ensure_ascii=False))

    deadline = time.time() + 45
    counts = {}
    while time.time() < deadline:
        accounts = agent.rpc("account.list").get("accounts") or []
        counts = {a.get("id", ""): a.get("mailCount", 0) for a in accounts}
        if counts.get(first_account_id, 0) == 2 and counts.get(second_id, 0) == 2:
            break
        time.sleep(0.5)
    if counts.get(first_account_id, 0) == 2 and counts.get(second_id, 0) == 2:
        ok("手动收信把两个账户都收完了", str(counts))
    else:
        fail("手动全部收信结果", str(counts))
    if int(imap_state.get("logins", 0)) >= 2:
        ok("两个账户都被收了一次", f"LOGIN {imap_state.get('logins')} 次")
    else:
        fail("登录次数", str(imap_state.get("logins")))
    if int(imap_state.get("max_active", 0)) <= 1:
        ok("手动收信同样按顺序执行")
    else:
        fail("并发连接", f"max_active={imap_state.get('max_active')}")
    state = agent.rpc("ui.state")
    if state.get("mailSyncing") is False:
        ok("收信结束后状态归位")
    else:
        fail("收信状态", json.dumps(state, ensure_ascii=False)[:200])


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build-dir", default=None)
    parser.add_argument("--app", default=None)
    parser.add_argument("--cli", default=None)
    parser.add_argument("--keep", action="store_true", help="保留临时数据目录，便于排查")
    parser.add_argument("--scenario", choices=["happy", "smtp-auth-fail", "multi-account-auto", "manual-sync-all", "html-mail"], default="happy",
                        help="happy=收信+发信全链路；smtp-auth-fail=认证失败后修复并重试")
    args = parser.parse_args()

    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    if sys.platform == "darwin":
        default_build = os.path.join(root, "build-mac12")
        app_rel = "Dearline.app/Contents/MacOS/Dearline"
    else:
        default_build = os.path.join(root, "build")
        app_rel = "dearline"
    build_dir = args.build_dir or default_build
    app = args.app or os.path.join(build_dir, app_rel)
    cli = args.cli or os.path.join(build_dir, "dearline-cli")
    for path, label in ((app, "应用"), (cli, "dearline-cli")):
        if not os.path.exists(path):
            print(f"[e2e] 找不到{label}：{path}")
            return 2

    mailboxes = HTML_MAILS if args.scenario == "html-mail" else MAILS
    imap_state = {"mailboxes": mailboxes, "commands": [], "store": []}
    smtp_state = {"commands": [], "rcpt": [], "messages": [], "reject_auth": False}
    imap_server = start_server(ImapHandler, imap_state)
    smtp_server = start_server(SmtpHandler, smtp_state)
    imap_port = imap_server.server_address[1]
    smtp_port = smtp_server.server_address[1]
    print(f"[e2e] 假 IMAP 127.0.0.1:{imap_port}，假 SMTP 127.0.0.1:{smtp_port}")

    work = tempfile.mkdtemp(prefix="dearline-e2e-")
    data_dir = os.path.join(work, "data")
    runtime_dir = os.path.join(work, "runtime")
    os.makedirs(data_dir, exist_ok=True)
    os.makedirs(runtime_dir, exist_ok=True)
    env = dict(os.environ)
    env["XDG_RUNTIME_DIR"] = runtime_dir
    if sys.platform != "darwin":
        # 构建机没有显示服务，用离屏平台跑真实事件循环。
        env.setdefault("QT_QPA_PLATFORM", "offscreen")
        env.setdefault("QT_QUICK_BACKEND", "software")

    log_path = os.path.join(work, "dearline.log")
    print(f"[e2e] 启动应用：{app}（日志 {log_path}）")
    proc = subprocess.Popen([app, "--data-dir", data_dir, "--log", log_path],
                            env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            text=True)
    agent = Agent(cli, env, runtime_dir)
    try:
        agent.wait_ready()
        ok("agent 已就绪", agent.agent_json)

        created = agent.rpc("account.create",
                            {"name": "E2E 测试邮箱", "email": "test@example.com", "switch": True})
        account_id = created["id"]
        ok("创建账户", account_id)

        agent.rpc("account.update", {
            "id": account_id,
            "imapHost": "127.0.0.1", "imapPort": imap_port, "imapSecurity": "none",
            "imapFolder": "INBOX",
            "smtpHost": "127.0.0.1", "smtpPort": smtp_port, "smtpSecurity": "none",
            "username": "test@example.com", "password": "secret",
            "mailSyncEnabled": True,
        })
        ok("写入 IMAP/SMTP 配置")

        if args.scenario == "smtp-auth-fail":
            check_smtp_retry(agent, smtp_state)
        elif args.scenario == "multi-account-auto":
            check_multi_auto(agent, imap_state, imap_port, account_id)
        elif args.scenario == "manual-sync-all":
            check_manual_all(agent, imap_state, imap_port, account_id)
        elif args.scenario == "html-mail":
            check_html_mail(agent, imap_state, account_id)
        else:
            check_happy(agent, imap_state, smtp_state, account_id)
        print("[e2e] SMTP 命令序列：")
        for cmd in smtp_state["commands"][:10]:
            print("        " + cmd)
    except Exception as exc:  # noqa: BLE001
        fail("异常", str(exc))
        if proc.poll() is not None and proc.stdout is not None:
            print("[e2e] 应用输出：")
            print(proc.stdout.read()[-2000:])
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            proc.kill()
        imap_server.shutdown()
        smtp_server.shutdown()
        if args.keep:
            print(f"[e2e] 保留临时目录：{work}")
        else:
            shutil.rmtree(work, ignore_errors=True)

    if FAILS:
        print(f"[e2e] 结果：{len(FAILS)} 项失败 — {'、'.join(FAILS)}")
        return 1
    print("[e2e] 结果：全部通过")
    return 0


if __name__ == "__main__":
    sys.exit(main())
