// alert_collector.h —— 告警聚合层：collect 收集事件，flush 汇总分片发送
#pragma once

#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "wecom_bot.h"

namespace alert {

struct AlertEvent {
    std::string type;    // 事件类型："中止任务"/"跳过账号"…
    std::string tag;     // 业务标识：账号、单号（可空）
    std::string reason;  // 原因
};

class AlertCollector {
public:
    explicit AlertCollector(WeComBot* bot) : bot_(bot) {}

    // 线程安全：业务可能并发产生事件
    void collect(std::string type, std::string tag, std::string reason) {
        std::lock_guard<std::mutex> lock(mutex_);
        events_.push_back(AlertEvent{std::move(type), std::move(tag), std::move(reason)});
    }

    // 流程终点调用一次（无论成败）。all_ok 决定结果行文案。
    // 无事件不发——正常跑完的任务不要打扰群。
    void flush(const std::string& title, bool all_ok) {
        std::vector<AlertEvent> events;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            events = std::move(events_);
        }
        if (events.empty() || !bot_) return;

        // 1) 按类型计数，生成"事件一览"表头行
        std::map<std::string, size_t> counts;
        for (const auto& ev : events) ++counts[ev.type];
        std::string summary;
        for (const auto& kv : counts) {
            if (!summary.empty()) summary += "，";
            summary += kv.first + "×" + std::to_string(kv.second);
        }

        // 2) 每条事件拼一行（行内格式与日志关键字一致，便于对照排查）
        std::vector<std::string> lines;
        lines.reserve(events.size());
        for (const auto& ev : events) {
            std::string line = "> " + ev.type;
            if (!ev.tag.empty()) line += ": " + ev.tag;
            line += "，原因: " + ev.reason;
            lines.push_back(std::move(line));
        }

        // 3) 按 kChunkBudget 预算分片（表头不参与行预算，见字段注释）
        std::vector<std::vector<std::string>> groups;
        std::vector<std::string> current;
        size_t used = 0;
        for (const auto& line : lines) {
            if (!current.empty() && used + line.size() + 1 > kChunkBudget) {
                groups.push_back(current);
                current.clear();
                used = 0;
            }
            current.push_back(line);
            used += line.size() + 1;   // +1 是行尾换行
        }
        if (!current.empty()) groups.push_back(current);

        // 4) 逐片发送
        for (size_t i = 0; i < groups.size(); ++i) {
            std::string content = "## " + title;
            if (groups.size() > 1) {
                content += "（" + std::to_string(i + 1) + "/" +
                           std::to_string(groups.size()) + "）";
            }
            content += "\n> 结果: " + std::string(all_ok ? "完成（存在跳过事件）" : "中止");
            content += "\n> 事件: " + summary + "\n";
            for (const auto& line : groups[i]) content += line + "\n";
            bot_->sendMarkdown(content);   // 失败仅记日志，绝不影响业务
        }
    }

private:
    // 企微 markdown 上限 4096 字节；3800 给表头留余量
    static constexpr size_t kChunkBudget = 3800;

    WeComBot* bot_;
    std::vector<AlertEvent> events_;
    std::mutex mutex_;
};

} // namespace alert
