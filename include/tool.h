#pragma once
#include<boost/json.hpp>
#include<string>
#include<vector>
#include<map>
#include<memory>
#include"async_https.h"

//======================================================================
// 核心接口定义
//======================================================================
// 工具参数定义
struct ToolParameter{
    std::string name;           // 参数名
    std::string type;           // string/int/number/boolean/array/object
    std::string description;    // 参数描述
    bool required = true;       // 是否必须
    boost::json::value default_value;              // 默认值（可选）
    std::vector<boost::json::value> enum_values;   // 枚举值（可选）
};

// 工具上下文
struct ToolContext{
    std::string session_id;     // 会话 ID
    std::string user_id;        // 用户 ID
    std::map<std::string, std::string> metadata;    // 附加信息
};

// 工具执行结果
struct ToolResult{
    bool success;               // 是否成功
    boost::json::value data;    // 返回数据
    std::string error_message;  // 错误信息（失败时）
    int64_t execution_time_ms;  // 执行耗时
};

// 工具接口
class ITool{
public:
    virtual ~ITool() = default;
    // 获取工具名称
    virtual std::string get_name() const = 0;
    // 获取工具描述
    virtual std::string get_description() const = 0;
    // 获取参数定义
    virtual std::vector<ToolParameter> get_parameters() const = 0;
    // 执行工具
    virtual boost::asio::awaitable<ToolResult> execute(const boost::json::value& arguements, const ToolContext& context) = 0;
    // 验证参数
    virtual bool validate_arguments(const boost::json::value& arguments) const;
    // 生成 JSON Schema
    virtual boost::json::object get_schema() const;
};

//======================================================================
// 工具管理器
//======================================================================
class ToolManager{
public:
    // 注册工具
    void register_tool(std::shared_ptr<ITool> tool);
    // 获取工具
    std::shared_ptr<ITool> get_tool(const std::string& name) const;  
    // 获取所有工具的 Schema
    boost::json::array get_all_schemas() const;
    // 执行工具
    boost::asio::awaitable<ToolResult> execute(
        const std::string& tool_name,
        const boost::json::value& arguments,
        const ToolContext& context
    );
    // 列出所有工具
    std::vector<std::string> list_tools() const;
private:
    std::map<std::string, std::shared_ptr<ITool>> tools_;
};

//======================================================================
// 工具列表
//======================================================================
// 天气查询工具（使用和风天气API）
class WeatherTool : public ITool{
public:
    WeatherTool(std::shared_ptr<AsyncHttpsClient> https) : https_(std::move(https)){}
    std::string get_name() const override;
    std::string get_description() const override;
    std::vector<ToolParameter> get_parameters() const override;
    boost::asio::awaitable<ToolResult> execute(const boost::json::value& arguements, const ToolContext& context) override;
private:
    std::shared_ptr<AsyncHttpsClient> https_;
    boost::asio::awaitable<boost::json::value> query_weather_api(const std::string& location, const int days);
};
// 计算器工具（使用exptrk头文件）
class CalculatorTool : public ITool{
public:
    std::string get_name() const override;
    std::string get_description() const override;
    std::vector<ToolParameter> get_parameters() const override;
    boost::asio::awaitable<ToolResult> execute(const boost::json::value& arguements, const ToolContext& context) override;
private:
    bool validate_expression(const std::string& expression);
};
// 时间工具
class TimeTool : public ITool{
public:
    std::string get_name() const override;
    std::string get_description() const override;
    std::vector<ToolParameter> get_parameters() const override;
    boost::asio::awaitable<ToolResult> execute(const boost::json::value& arguements, const ToolContext& context) override;
};