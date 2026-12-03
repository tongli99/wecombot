// wecom_bot.cpp —— 发送层实现：fork/exec 系统 curl，零第三方依赖
#include "wecom_bot.h"

#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cctype>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace alert {

namespace {

// 极简日志：独立 demo 项目直接写 stderr；集成进你的项目时替换为你的日志设施
void logError(const std::string& msg) { fprintf(stderr, "[alert] %s\n", msg.c_str()); }

// JSON 字符串转义：引号/反斜杠/控制字符，UTF-8 中文原样保留
std::string escapeJsonString(const std::string& s) {
    static const char hex[] = "0123456789abcdef";
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20) {           // 其余控制字符按 \u00XX 转义
                    out += "\\u00";
                    out += hex[(c >> 4) & 0xf];
                    out += hex[c & 0xf];
                } else {
                    out += static_cast<char>(c);  // UTF-8 字节原样透传
                }
        }
    }
    return out;
}

// 容错地从响应中提取 errcode 的值。
// 不要写 response.find("\"errcode\":0")：那是在对 JSON 的空白做假设——
// {"errcode":0,...} 与 {"errcode": 0, ...} 都是合法序列化，一个空格就能让
// 字符串匹配静默失效（本地联调的 mock 服务最容易踩这个坑）。
bool parseErrcode(const std::string& response, long& code) {
    const size_t key = response.find("\"errcode\"");
    if (key == std::string::npos) return false;
    const size_t colon = response.find(':', key);
    if (colon == std::string::npos) return false;
    size_t p = colon + 1;
    while (p < response.size() && isspace(static_cast<unsigned char>(response[p]))) ++p;
    char* end = nullptr;
    code = strtol(response.c_str() + p, &end, 10);
    return end != response.c_str() + p;
}

} // namespace

WeComBot::WeComBot(const std::string& webhook) {
    // 兼容误填完整 URL 的配置：以 http(s):// 开头直接用，否则按纯 key 拼前缀
    if (webhook.rfind("https://", 0) == 0 || webhook.rfind("http://", 0) == 0) {
        url_ = webhook;
    } else {
        url_ = "https://qyapi.weixin.qq.com/cgi-bin/webhook/send?key=" + webhook;
    }
    // 忽略 SIGPIPE：子进程提前退出时，父进程写管道拿到 EPIPE 错误码而非被信号终止
    // ——别让一条发不出去的告警杀死业务进程（旁路原则）。进程级全局设置，一次即可。
    signal(SIGPIPE, SIG_IGN);
}

bool WeComBot::sendText(const std::string& content) {
    if (content.empty()) return false;
    return post("{\"msgtype\":\"text\",\"text\":{\"content\":\""
                + escapeJsonString(content) + "\"}}");
}

bool WeComBot::sendMarkdown(const std::string& content) {
    if (content.empty()) return false;
    return post("{\"msgtype\":\"markdown\",\"markdown\":{\"content\":\""
                + escapeJsonString(content) + "\"}}");
}

bool WeComBot::post(const std::string& json_body) {
    // inpipe 送 body 进 curl 的 stdin，outpipe 收 curl 的 stdout/stderr 回响应
    int inpipe[2];
    int outpipe[2];
    if (pipe(inpipe) != 0 || pipe(outpipe) != 0) {
        logError("webhook 告警: 创建管道失败: " + std::string(strerror(errno)));
        return false;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(inpipe[0]); close(inpipe[1]);
        close(outpipe[0]); close(outpipe[1]);
        logError("webhook 告警: fork 失败: " + std::string(strerror(errno)));
        return false;
    }

    if (pid == 0) {
        // ── 子进程 ──
        close(inpipe[1]);
        dup2(inpipe[0], STDIN_FILENO);
        close(inpipe[0]);
        close(outpipe[0]);
        dup2(outpipe[1], STDOUT_FILENO);
        dup2(outpipe[1], STDERR_FILENO);
        close(outpipe[1]);
        // execlp 参数走数组、无 shell 介入；-m 10 硬超时，网络故障最多阻塞业务 10 秒
        execlp("curl", "curl", "-s", "-f", "-m", "10", "-X", "POST",
               "-H", "Content-Type: application/json",
               "-d", "@-",
               url_.c_str(), static_cast<char*>(nullptr));
        _exit(127);   // exec 失败才走到这里（例如目标机没装 curl）
    }

    // ── 父进程 ──
    close(inpipe[0]);
    close(outpipe[1]);

    // 1) 写 body：EINTR 重试；SIGPIPE 已忽略，子进程先退出时拿到 EPIPE 而非被杀
    const char* data = json_body.data();
    size_t remaining = json_body.size();
    while (remaining > 0) {
        ssize_t n = write(inpipe[1], data, remaining);
        if (n > 0) {
            data += n;
            remaining -= static_cast<size_t>(n);
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            break;
        }
    }
    close(inpipe[1]);             // 关写端，curl 读到 EOF 即 body 结束

    // 2) 读回响应
    std::string response;
    char buf[512];
    while (true) {
        ssize_t n = read(outpipe[0], buf, sizeof(buf));
        if (n > 0) {
            response.append(buf, static_cast<size_t>(n));
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            break;                // EOF 或错误
        }
    }
    close(outpipe[0]);

    // 3) 回收子进程，防止僵尸
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}

    // 4) 业务校验：企微业务失败（key 无效/超限/限频）也返回 HTTP 200，必须看 errcode
    long errcode = -1;
    const bool api_ok = parseErrcode(response, errcode) && errcode == 0;
    const bool ok = WIFEXITED(status) && WEXITSTATUS(status) == 0 && api_ok;
    if (!ok) {
        std::string detail;
        if (WIFEXITED(status)) {
            detail += "（curl退出码: " + std::to_string(WEXITSTATUS(status)) + "）";
        } else {
            detail += "（curl被信号终止: " + std::to_string(WTERMSIG(status)) + "）";
        }
        if (!response.empty()) detail += "（响应: " + response.substr(0, 200) + "）";
        logError("webhook 告警发送失败" + detail + "，不影响业务流程");
    }
    return ok;
}

} // namespace alert
