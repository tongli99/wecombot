# wecomBot

企业微信群机器人（群 webhook）告警的 C++ 最小实现：**三个文件、零第三方依赖**。

## 它是什么

- **发送层** `WeComBot`：`fork/exec` 系统 curl 发送 HTTPS POST，自带 SIGPIPE 忽略、
  EINTR 重试、僵尸进程回收、10 秒硬超时；发送失败只记日志、绝不抛异常
  （旁路原则——告警通道不能伤害业务）。
- **聚合层** `AlertCollector`：业务过程中 `collect()` 收集事件，流程终点 `flush()`
  汇总为一条 markdown 消息；超过 4096 字节自动分片，序号写在标题里。
  无事件不发送，key 为空不发送。

## 依赖

- Linux / macOS（POSIX；Windows 不适用，需用 `CreateProcess` 重写发送层）
- C++17 编译器（GCC ≥ 7 / Clang ≥ 5）
- CMake ≥ 3.10
- **系统 curl 命令**（运行时依赖，非链接库）

## 构建

```bash
mkdir build && cd build
cmake ..
make
```

## 运行

webhook key 来自群机器人：**群设置 → 群机器人 → 添加机器人 → 复制 Webhook 地址**。

下载好企业微信，登录进群后，参考下面步骤：

![申请key](image/applyBot.png)

```bash
# 方式一：命令行传 key（或完整 URL）
./build/wecombot_demo 693a91f6-7xxx-4bc4-97a0-0ec2sifa5aaa

# 方式二：环境变量
export WECOM_WEBHOOK_KEY=<你的key>
./build/wecombot_demo
```

demo 依次发送：text 消息、带三种字体颜色的 markdown 消息、一条聚合告警
（含 100+ 条事件，演示 4096 字节自动分片）。

![编译运行](image/build.png)

企业微信群消息参考：

![企业微信群消息参考](image/wecomResult.png)

## 集成进你自己的项目

只需三个文件：`include/wecom_bot.h`、`include/alert_collector.h`、`src/wecom_bot.cpp`。
把 `src/wecom_bot.cpp` 里匿名命名空间的 `logError` 换成你的日志设施即可。

典型用法（收口 + 聚合）：

```cpp
alert::WeComBot bot(config.wecom_webhook_key);   // key 为空则不发送
alert::AlertCollector alerts(&bot);

// 业务过程中：结果级与过程级两个收口函数，日志与告警同源
void abortAndAlert(const std::string& reason) {
    LOG_ERROR("中止任务，原因: %s", reason.c_str());
    alerts.collect("中止任务", "", reason);
}
void logSkipEvent(const std::string& type, const std::string& tag, const std::string& reason) {
    LOG_ERROR("%s: %s，原因: %s", type.c_str(), tag.c_str(), reason.c_str());
    alerts.collect(type, tag, reason);
}

// 流程终点（无论成败）flush 一次
alerts.flush("XX系统告警（节点 1）", all_ok);
```

或 CMake 子项目方式：`add_subdirectory(wecomBot)` 后链接 `wecombot` 目标。

## 安全须知

- **webhook 地址就是凭证**：拿到 URL 的人可以直接向你的群发消息。
  不要提交进 git，不要发到公开场合；泄漏后唯一处置是删除机器人重建。
- fork/exec 方案下 URL 会短暂出现在 `ps` 进程列表里；本机多用户环境请改用
  libcurl 进程内发送。

## 硬性限制（来自企业微信官方文档 https://developer.work.weixin.qq.com/document/path/91770）

| 项 | 限制 |
| --- | --- |
| text content | ≤ 2048 字节（UTF-8） |
| markdown content | ≤ 4096 字节（UTF-8），超限分片 |
| 发送频率 | 每机器人 20 条/分钟 |
| markdown 语法 | 子集：标题/加粗/链接/行内代码/引用/三种字体颜色 |
| 响应 | 业务失败也返回 HTTP 200，结果看响应体 `errcode` |
