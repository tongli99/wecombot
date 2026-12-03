// wecom_bot.h —— 企业微信群机器人客户端，仅依赖 POSIX 与系统 curl
#pragma once

#include <string>

namespace alert {

/**
 * @brief 企业微信群机器人客户端。
 *
 * 设计约定（旁路原则落在代码上就是这三条）：
 *   1. 发送失败只返回 false 并记日志，绝不抛异常；
 *   2. 兼容传 webhook key 或完整 URL 两种配置写法；
 *   3. 构造时一次性忽略 SIGPIPE（进程级设置，见实现文件注释）。
 */
class WeComBot {
public:
    explicit WeComBot(const std::string& webhook_key_or_url);

    bool sendText(const std::string& content);     // content ≤ 2048 字节(UTF-8)
    bool sendMarkdown(const std::string& content); // content ≤ 4096 字节(UTF-8)

private:
    bool post(const std::string& json_body);

    std::string url_;
};

} // namespace alert
