# ToolPilot

基于 C++20 / Boost.Asio 协程的异步 LLM 工具调度后端服务。

通过 HTTP/1.1 接入对话，调度本地工具（天气查询、数学计算、多时区时间），并基于 DeepSeek Function Calling 完成多轮工具调用与结果回传。

## 核心特性

- **C++20 协程全异步架构**：基于 `awaitable` / `co_spawn` 实现 HTTP 服务与上游 HTTPS 请求，等待网络 IO 期间不阻塞线程
- **会话隔离与串行化**：每个 `session_id` 绑定独立 `strand`，同会话串行、不同会话并行；支持定时清理过期会话
- **异步 HTTPS 客户端**：支持 TLS 1.2+、SNI、证书主机名校验、连接/读写超时、gzip 自动解压、响应体大小限制
- **工具插件框架**：`ITool` 接口 + `ToolManager` 注册/调度，自动生成 JSON Schema 并校验参数类型、必填与枚举值
- **DeepSeek Function Calling**：多轮 `tool_calls` 调度、工具结果回传、失败重试与调用次数上限控制
- **内置工具**：
  - `get_weather`：和风天气 API，支持当前实时天气与未来 1-30 天预报
  - `calculate`：基于 ExprTk 的数学表达式求值
  - `get_current_time`：多时区时间格式化

## 技术栈

- C++20
- Boost.Asio / Boost.Beast / Boost.JSON
- OpenSSL
- zlib
- ExprTk
- DeepSeek API
- 和风天气 API
- CMake

## 目录结构

```text
include/              项目头文件
include/third_party/  第三方头文件
src/                  源文件
CMakeLists.txt        构建配置
.env.example          环境变量示例