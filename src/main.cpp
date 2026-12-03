// main.cpp —— 使用示例：向群机器人发送演示消息，覆盖三种典型用法
//
// 运行：./wecombot_demo <webhook_key 或完整URL>
//   或先 export WECOM_WEBHOOK_KEY=<你的key>
#include "alert_collector.h"
#include "wecom_bot.h"

#include <cstdio>
#include <cstdlib>
#include <string>

int main(int argc, char* argv[]) {
    // webhook key（或完整 URL）：命令行参数优先，其次环境变量
    const char* env = std::getenv("WECOM_WEBHOOK_KEY");
    const std::string webhook = (argc > 1) ? argv[1] : (env ? env : "");
    if (webhook.empty()) {
        std::fprintf(stderr,
            "企业微信群机器人 demo\n\n"
            "用法: %s <webhook_key 或完整URL>\n"
            "  或先设置环境变量: export WECOM_WEBHOOK_KEY=<你的key>\n",
            argv[0]);
        return 1;
    }

    alert::WeComBot bot(webhook);

    // ── 示例 1：text 消息（最简单的连通性验证）──
    bot.sendText("wecomBot 接入成功：这是一条 text 演示消息");

    // ── 示例 2：markdown 消息（3 种内置字体颜色）──
    bot.sendMarkdown(
        "## wecomBot 演示\n"
        "> 状态: <font color=\"info\">运行中</font>\n"
        "> 说明: <font color=\"comment\">灰色注释文字</font>\n"
        "> 告警: <font color=\"warning\">橙红色强调文字</font>");

    // ── 示例 3：告警聚合（collect 收集、flush 汇总分片发送）──
    // 模拟一次批处理任务的告警收口：过程中 collect，终点 flush 一次
    alert::AlertCollector collector(&bot);
    collector.collect("中止任务", "", "数据库备份失败（SQL: DROP TABLE IF EXISTS demo_back）");
    collector.collect("跳过账号", "10001", "业务数据查询失败");
    collector.collect("跳过账号", "10002", "账号密码解密失败");
    // 再塞 100 条事件，演示内容超过 4096 字节后的自动分片
    for (int i = 0; i < 100; ++i) {
        collector.collect("跳过记录", "acc" + std::to_string(i),
                          "超长事件行，用于演示 4096 字节自动分片逻辑");
    }
    collector.flush("wecomBot 演示告警（节点 1）", false);

    std::fprintf(stderr, "demo 完成，请到群里查看消息\n");
    return 0;
}
