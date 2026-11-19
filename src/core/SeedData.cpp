#include "core/SeedData.h"

#include <QDate>
#include <QTime>

namespace Dearline {

namespace {
QDateTime at(int daysAgo, int hour, int minute, int second = 0)
{
    return QDateTime(QDate::currentDate().addDays(-daysAgo), QTime(hour, minute, second));
}

Attachment pdfAgenda()
{
    Attachment a;
    a.name = QStringLiteral("设计评审议程.pdf");
    a.mime = QStringLiteral("application/pdf");
    a.size = 1258291;
    return a;
}
} // namespace

QVector<Mail> buildSeed()
{
    QVector<Mail> mails;

    {
        Mail m;
        m.id = QStringLiteral("m-1001");
        m.threadId = QStringLiteral("t-1001");
        m.fromName = QStringLiteral("林激");
        m.fromEmail = QStringLiteral("lin.ji@xindong.design");
        m.to = {QStringLiteral("我 <me@dearline.app>")};
        m.subject = QStringLiteral("本周设计评审");
        m.body = QStringLiteral(
            "大家好，\n\n"
            "本周设计评审安排在周五 14:30。\n\n"
            "会前请看一下附件，并在评审前补充意见。\n\n"
            "谢谢，林激");
        m.date = at(0, 10, 42);
        m.folder = QStringLiteral("inbox");
        m.labels = {QStringLiteral("project")};
        m.avatar = QStringLiteral("LC");
        m.attachments = {pdfAgenda()};
        mails << m;
    }
    {
        Mail m;
        m.id = QStringLiteral("m-1002");
        m.threadId = QStringLiteral("t-1002");
        m.fromName = QStringLiteral("张璐");
        m.fromEmail = QStringLiteral("zhang.lu@xindong.design");
        m.to = {QStringLiteral("我 <me@dearline.app>")};
        m.subject = QStringLiteral("测试计划更新");
        m.body = QStringLiteral(
            "Hi all，\n\n"
            "测试计划已更新，新增了移动端兼容性测试及回归测试用例，请在周二前完成一轮走查。\n\n"
            "重点覆盖：\n"
            "1. 多端登录与消息同步\n"
            "2. 弱网环境下的草稿保存\n"
            "3. 附件上传中断后的续传\n\n"
            "有问题随时找我。\n\n张璐");
        m.date = at(0, 9, 26);
        m.folder = QStringLiteral("inbox");
        m.unread = true;
        m.avatar = QStringLiteral("ZL");
        mails << m;
    }
    {
        Mail m;
        m.id = QStringLiteral("m-1003");
        m.threadId = QStringLiteral("t-1003");
        m.fromName = QStringLiteral("见信团队");
        m.fromEmail = QStringLiteral("team@jianxin.app");
        m.to = {QStringLiteral("我 <me@dearline.app>")};
        m.subject = QStringLiteral("欢迎使用见信");
        m.body = QStringLiteral(
            "感谢你使用见信！你可以高效地收发邮件。\n\n"
            "几个小提示：\n"
            "· 按 ⌘K 可以搜索全部邮件\n"
            "· 在设置中绑定团队邮箱后，可邀请成员协作\n"
            "· Agent 可以通过本地接口读写邮件，详见设置中的「Agent 接入」\n\n"
            "—— 见信团队");
        m.date = at(0, 8, 17);
        m.folder = QStringLiteral("inbox");
        m.unread = true;
        m.avatar = QStringLiteral("见");
        mails << m;
    }
    {
        Mail m;
        m.id = QStringLiteral("m-1004");
        m.threadId = QStringLiteral("t-1004");
        m.fromName = QStringLiteral("王捷");
        m.fromEmail = QStringLiteral("wang.jie@xindong.design");
        m.to = {QStringLiteral("我 <me@dearline.app>")};
        m.subject = QStringLiteral("视觉素材已更新");
        m.body = QStringLiteral(
            "品牌视觉素材已上传至项目文件夹，包含最新的 Logo、字重规范与深色模式配色。\n\n"
            "设计稿：品牌视觉 v2.3\n"
            "如有问题，请在评审时一起讨论。\n\n王捷");
        m.date = at(1, 16, 40);
        m.folder = QStringLiteral("inbox");
        m.avatar = QStringLiteral("WJ");
        m.starred = true;
        {
            Attachment spec;
            spec.name = QStringLiteral("品牌视觉规范.pdf");
            spec.mime = QStringLiteral("application/pdf");
            spec.size = 2457600;
            m.attachments = {spec};
        }
        mails << m;
    }
    {
        Mail m;
        m.id = QStringLiteral("m-1005");
        m.threadId = QStringLiteral("t-1005");
        m.fromName = QStringLiteral("陈妍");
        m.fromEmail = QStringLiteral("chen.yan@xindong.design");
        m.to = {QStringLiteral("我 <me@dearline.app>")};
        m.subject = QStringLiteral("下周同步会议");
        m.body = QStringLiteral(
            "下周一 10:00 进行项目同步会议，届时将对进度与风险做一次对齐。\n\n"
            "会议链接稍后发出，请提前准备各自模块的进展。\n\n陈妍");
        m.date = at(1, 11, 20);
        m.folder = QStringLiteral("inbox");
        m.avatar = QStringLiteral("CY");
        mails << m;
    }
    {
        Mail m;
        m.id = QStringLiteral("m-1006");
        m.threadId = QStringLiteral("t-1006");
        m.fromName = QStringLiteral("刘欣");
        m.fromEmail = QStringLiteral("liu.xin@xindong.design");
        m.to = {QStringLiteral("我 <me@dearline.app>")};
        m.subject = QStringLiteral("需求评审记录");
        m.body = QStringLiteral(
            "这是本周需求评审的会议纪要，已整理并附在邮件中。\n\n"
            "结论：\n"
            "· 本周确认 6 个需求进入设计阶段\n"
            "· 消息中心合并到统一收件箱\n"
            "· 下周三前给出交互稿\n\n刘欣");
        m.date = at(2, 14, 5);
        m.folder = QStringLiteral("inbox");
        m.labels = {QStringLiteral("project")};
        m.avatar = QStringLiteral("LX");
        mails << m;
    }
    {
        Mail m;
        m.id = QStringLiteral("m-1007");
        m.threadId = QStringLiteral("t-1007");
        m.fromName = QStringLiteral("设计周刊");
        m.fromEmail = QStringLiteral("weekly@designletter.cc");
        m.to = {QStringLiteral("我 <me@dearline.app>")};
        m.subject = QStringLiteral("第 128 期 · 界面里的留白");
        m.body = QStringLiteral(
            "本周我们聊聊界面里的留白：它不只是空白，而是节奏。\n\n"
            "· 留白如何建立层级\n"
            "· 三栏布局的呼吸感\n"
            "· 从密度到松弛的五个方法\n\n"
            "阅读全文请访问设计周刊网站。");
        m.date = at(3, 9, 0);
        m.folder = QStringLiteral("inbox");
        m.labels = {QStringLiteral("subscription")};
        m.unread = true;
        m.avatar = QStringLiteral("周");
        mails << m;
    }
    {
        Mail m;
        m.id = QStringLiteral("m-1008");
        m.threadId = QStringLiteral("t-1002");
        m.fromName = QStringLiteral("我");
        m.fromEmail = QStringLiteral("me@dearline.app");
        m.to = {QStringLiteral("张璐 <zhang.lu@xindong.design>")};
        m.subject = QStringLiteral("Re: 测试计划更新");
        m.body = QStringLiteral(
            "收到，我今晚会走查一遍移动端的兼容性用例，明天上午同步结果。\n\n"
            "> 测试计划已更新，新增了移动端兼容性测试及回归测试用例。");
        m.date = at(0, 10, 5);
        m.folder = QStringLiteral("sent");
        m.avatar = QStringLiteral("我");
        mails << m;
    }
    {
        Mail m;
        m.id = QStringLiteral("m-1009");
        m.threadId = QStringLiteral("t-1009");
        m.fromName = QStringLiteral("我");
        m.fromEmail = QStringLiteral("me@dearline.app");
        m.to = {QStringLiteral("林激 <lin.ji@xindong.design>")};
        m.subject = QStringLiteral("关于设计评审的补充");
        m.body = QStringLiteral(
            "林激你好，\n\n"
            "关于周五的评审，我补充两点：\n"
            "1. 登录流程的空状态需要再过一遍\n"
            "2. 邮件列表的未读样式建议统一\n\n"
            "—— 待补充附件");
        m.date = at(0, 11, 5);
        m.folder = QStringLiteral("drafts");
        m.avatar = QStringLiteral("我");
        mails << m;
    }
    {
        Mail m;
        m.id = QStringLiteral("m-1010");
        m.threadId = QStringLiteral("t-1010");
        m.fromName = QStringLiteral("林激");
        m.fromEmail = QStringLiteral("lin.ji@xindong.design");
        m.to = {QStringLiteral("我 <me@dearline.app>")};
        m.subject = QStringLiteral("上周评审结论");
        m.body = QStringLiteral(
            "上周评审的结论已经整理进项目文档：\n\n"
            "· 收件箱采用三栏布局\n"
            "· 阅读区保留附件卡片\n"
            "· 统一使用蓝色作为主色\n\n林激");
        m.date = at(5, 17, 30);
        m.folder = QStringLiteral("archive");
        m.avatar = QStringLiteral("LC");
        mails << m;
    }
    {
        Mail m;
        m.id = QStringLiteral("m-1011");
        m.threadId = QStringLiteral("t-1011");
        m.fromName = QStringLiteral("会员中心");
        m.fromEmail = QStringLiteral("promo@example.com");
        m.to = {QStringLiteral("我 <me@dearline.app>")};
        m.subject = QStringLiteral("恭喜您获得年度会员");
        m.body = QStringLiteral("点击链接领取您的年度会员权益，活动仅剩 24 小时。");
        m.date = at(6, 12, 0);
        m.folder = QStringLiteral("spam");
        m.unread = true;
        m.avatar = QStringLiteral("会");
        mails << m;
    }
    {
        Mail m;
        m.id = QStringLiteral("m-1012");
        m.threadId = QStringLiteral("t-1012");
        m.fromName = QStringLiteral("账单中心");
        m.fromEmail = QStringLiteral("billing@example.com");
        m.to = {QStringLiteral("我 <me@dearline.app>")};
        m.subject = QStringLiteral("旧版账单已失效");
        m.body = QStringLiteral("您有一张 2024 年的旧版账单已失效，请前往账单中心查看。");
        m.date = at(9, 8, 30);
        m.folder = QStringLiteral("trash");
        m.avatar = QStringLiteral("账");
        mails << m;
    }
    {
        Mail m;
        m.id = QStringLiteral("m-1013");
        m.threadId = QStringLiteral("t-1013");
        m.fromName = QStringLiteral("陈妍");
        m.fromEmail = QStringLiteral("chen.yan@xindong.design");
        m.to = {QStringLiteral("我 <me@dearline.app>")};
        m.subject = QStringLiteral("下一季度路线图");
        m.body = QStringLiteral(
            "下一季度的路线图初稿已经出来了，重点有三块：\n\n"
            "1. 邮件客户端的多账号能力\n"
            "2. Agent 协作与自动化规则\n"
            "3. 移动端体验补齐\n\n"
            "请在本周内把意见写在文档批注里。\n\n陈妍");
        m.date = at(4, 9, 15);
        m.folder = QStringLiteral("inbox");
        m.labels = {QStringLiteral("project")};
        m.starred = true;
        m.avatar = QStringLiteral("CY");
        mails << m;
    }
    {
        Mail m;
        m.id = QStringLiteral("m-1014");
        m.threadId = QStringLiteral("t-1014");
        m.fromName = QStringLiteral("系统通知");
        m.fromEmail = QStringLiteral("no-reply@dearline.app");
        m.to = {QStringLiteral("我 <me@dearline.app>")};
        m.subject = QStringLiteral("存储空间使用提醒");
        m.body = QStringLiteral("你的邮箱存储空间已使用 82%，建议清理归档中的大附件。");
        m.date = at(4, 18, 20);
        m.folder = QStringLiteral("inbox");
        m.avatar = QStringLiteral("系");
        mails << m;
    }
    {
        Mail m;
        m.id = QStringLiteral("m-1015");
        m.threadId = QStringLiteral("t-1015");
        m.fromName = QStringLiteral("王捷");
        m.fromEmail = QStringLiteral("wang.jie@xindong.design");
        m.to = {QStringLiteral("我 <me@dearline.app>")};
        m.subject = QStringLiteral("图标导出 & 命名规范");
        m.body = QStringLiteral(
            "图标已按 20 / 24 两档导出，命名统一为 kebab-case。\n\n"
            "请在实现时保持 1.5px 的描边，圆角端点。\n\n王捷");
        m.date = at(5, 10, 12);
        m.folder = QStringLiteral("inbox");
        m.avatar = QStringLiteral("WJ");
        mails << m;
    }

    {
        Mail m;
        m.id = QStringLiteral("m-1016");
        m.threadId = QStringLiteral("t-1001");
        m.fromName = QStringLiteral("林激");
        m.fromEmail = QStringLiteral("lin.ji@xindong.design");
        m.to = {QStringLiteral("我 <me@dearline.app>")};
        m.subject = QStringLiteral("Re: 本周设计评审");
        m.body = QStringLiteral(
            "补充一下议程：\n\n"
            "1. 登录流程走查\n"
            "2. 收件箱的信息层级\n"
            "3. 附件与标签的交互\n\n"
            "周五见。\n\n林激");
        m.date = at(3, 8, 0);
        m.folder = QStringLiteral("inbox");
        m.avatar = QStringLiteral("LC");
        mails << m;
    }
    {
        Mail m;
        m.id = QStringLiteral("m-1017");
        m.threadId = QStringLiteral("t-1005");
        m.fromName = QStringLiteral("陈妍");
        m.fromEmail = QStringLiteral("chen.yan@xindong.design");
        m.to = {QStringLiteral("我 <me@dearline.app>")};
        m.subject = QStringLiteral("Re: 下周同步会议");
        m.body = QStringLiteral("会议链接已经发到日历，请查收。\n\n陈妍");
        m.date = at(3, 9, 40);
        m.folder = QStringLiteral("inbox");
        m.avatar = QStringLiteral("CY");
        mails << m;
    }

    return mails;
}

} // namespace Dearline
