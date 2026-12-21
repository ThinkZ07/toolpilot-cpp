# ToolPilot

基于 C++17 / Boost.Asio 的 LLM 工具调度后端服务。

支持通过 HTTP 接入对话，调度本地工具（天气查询、数学计算、多时区时间），并通过 DeepSeek Function Calling 完成多轮工具调用与结果回传。

## 功能

- 多线程 HTTP/1.1 服务：路由、Session 管理、请求解析
- 通用 HTTPS 客户端：OpenSSL TLS、SNI、GET/POST、gzip 解压
- 工具插件框架：`ITool` 接口 + `ToolManager` 注册/调度
- JSON Schema 自动生成与参数校验（类型、必填、枚举）
- DeepSeek Function Calling：多轮 `tool_calls` 执行、结果回传、失败重试
- 已内置工具：
  - `get_weather`：和风天气实时天气
  - `calculate`：ExprTk 数学表达式求值
  - `get_current_time`：多时区时间格式化

## 技术栈

- C++17
- Boost.Asio / Boost.Beast / Boost.JSON
- OpenSSL
- zlib
- ExprTk
- DeepSeek API
- 和风天气 API

## 目录结构

```text
include/              项目头文件
include/third_party/  第三方头文件
src/                  源文件
CMakeLists.txt        构建配置
.env.example          环境变量示例