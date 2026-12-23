#include"tool.h"
#include"utils.h"
#include"third_party/exprtk.hpp"
#include<set>
#include<ctime>
#include<iostream>

bool ITool::validate_arguments(const boost::json::value& arguments) const{
    // 顶层必须是 object
    if(!arguments.is_object()){
        return false;
    }
    const auto& argu = arguments.as_object();
    // 收集声明的参数
    const auto param = get_parameters();
    std::set<std::string> declared;
    for(const auto& p : param){
        declared.insert(p.name);
    }
    // 是否传了未声明的参数
    for(const auto& a : argu){
        if(declared.find(std::string(a.key())) == declared.end()){
            return false;
        }
    }
    // 是否正确传了所需参数
    for(const auto& p : param){
        auto it = argu.find(p.name);
        bool present = (it != argu.end());
        if(!present){
            if(p.required){
                return false;
            }
            continue;
        }
        const boost::json::value& v = it->value();
        if(v.is_null()){
            if(p.required && !p.default_value.is_null()){
                continue;   // 必填但有默认值
            }
            if(!p.required){
                continue;
            }
            return false;
        }
        // 类型校验
        if(!check_type(v, p.type)){
            return false;
        }
        // 枚举校验
        if(!p.enum_values.empty()){
            bool match = false;
            for(const auto& ev : p.enum_values){
                if(v == ev){
                    match = true;
                }
            }
            if(!match){
                return false;
            }
        }
    }
    return true;
}

// schema eg.
// {
//   "type": "function",
//   "function": {
//     "name": "get_weather",
//     "description": "查询指定城市的天气",
//     "parameters": {
//       "type": "object",
//       "properties": {
//         "city": {
//           "type": "string",
//           "description": "城市名，如北京、上海"
//         },
//         "unit": {
//           "type": "string",
//           "description": "温度单位",
//           "enum": ["celsius", "fahrenheit"],
//           "default": "celsius"
//         },
//         "days": {
//           "type": "integer",
//           "description": "预报天数，1-7",
//           "default": 7
//         }
//       },
//       "required": ["city"]
//     }
//   }
// }
boost::json::object ITool::get_schema() const{
    boost::json::object parameters;
    parameters["type"] = "object";
    parameters["properties"] = boost::json::object{};
    parameters["required"] = boost::json::array{};
    boost::json::object function;
    function["name"] = get_name();
    function["description"] = get_description();
    function["parameters"] = std::move(parameters);
    boost::json::object schema;
    schema["type"] = "function";
    schema["function"] = std::move(function);
    auto& param_obj = schema["function"].as_object()["parameters"].as_object();
    auto& properties = param_obj["properties"].as_object();
    auto& required = param_obj["required"].as_array();
    for(const auto& param : get_parameters()){
        boost::json::object param_schema;
        param_schema["type"] = param.type;
        param_schema["description"] = param.description;
        if(!param.default_value.is_null()){
            param_schema["default"] = param.default_value;
        }
        if(!param.enum_values.empty()){
            boost::json::array enums;
            for(const auto& v : param.enum_values){
                enums.push_back(v);
            }
            param_schema["enum"] = std::move(enums);
        }
        properties[param.name] = std::move(param_schema);
        if(param.required){
            required.push_back(boost::json::value(param.name));
        }
    }
    return schema;
}
//======================================================================
// 工具管理器
//======================================================================
void ToolManager::register_tool(std::shared_ptr<ITool> tool){
    if(!tool){
        throw std::runtime_error("工具不能为空");
    }
    std::string name = tool->get_name();
    if(tools_.count(name)){
        std::cerr << "Warning: 工具" << name << "已经出现，将覆写\n";
    }
    tools_[name] = tool;
    std::cout << "成功注册工具: " << name << '\n';
}

std::shared_ptr<ITool> ToolManager::get_tool(const std::string& name) const{
    auto it = tools_.find(name);
    return it == tools_.end() ? nullptr : it->second;
}

boost::json::array ToolManager::get_all_schemas() const{
    boost::json::array schemas;
    for(const auto& tool : tools_){
        schemas.push_back(tool.second->get_schema());
    }
    return schemas;
}

boost::asio::awaitable<ToolResult> ToolManager::execute(const std::string& tool_name, const boost::json::value& arguments, const ToolContext& context){
    auto start = std::chrono::steady_clock::now();
    auto tool = get_tool(tool_name);
    if(!tool){
        co_return make_result<ToolResult>(false, nullptr, "未找到工具: " + tool_name, start);
    }
    co_return co_await tool->execute(arguments, context);
}

std::vector<std::string> ToolManager::list_tools() const{
    std::vector<std::string> list;
    for(const auto& tool : tools_){
        list.push_back(tool.second->get_name());
    }
    return list;
}

//======================================================================
// 工具列表
//======================================================================
std::string WeatherTool::get_name() const{
    return "get_weather";
}

std::string WeatherTool::get_description() const{
    return "获取指定城市的当前天气信息，包括温度、天气状况、湿度等";
}

std::vector<ToolParameter> WeatherTool::get_parameters() const{
    ToolParameter location;
    location.name = "location";
    location.type = "string";
    location.description = "城市名称，如：北京、上海、纽约";
    location.required = true;
    ToolParameter days;
    days.name = "days";
    days.type = "integer";
    days.description = "预报天数，支持 1-30 天，1表示明天，2表示后天、具体日期则减去今天的日期，今天的日期可以调用get_current_time获得";
    days.required = false;
    return {location, days};
}

boost::asio::awaitable<ToolResult> WeatherTool::execute(const boost::json::value& arguements, const ToolContext&){
    auto start = std::chrono::steady_clock::now();
    if(!validate_arguments(arguements)){
        co_return make_result<ToolResult>(false, nullptr, "参数校验失败", start);
    }
    std::string location = get_string_or(arguements, "location", "");
    int days = 0;
    if(arguements.as_object().contains("days") && arguements.at("days").is_number()){
        days = static_cast<int>(arguements.at("days").as_int64());
    }
    if(location.empty()){
        co_return make_result<ToolResult>(false, nullptr, "location 参数不能为空", start);
    }
    try{
        auto data = co_await query_weather_api(location, days);
        co_return make_result<ToolResult>(true, data, "", start);
    }
    catch(const std::exception& e){
        co_return make_result<ToolResult>(false, nullptr, e.what(), start);
    }
}

boost::asio::awaitable<boost::json::value> WeatherTool::query_weather_api(const std::string& location, const int days){
    const std::string api_host = get_env_required("QWEATHER_API_HOST");
    const std::string api_key = get_env_required("QWEATHER_API_KEY");
    std::map<std::string, std::string> headers = {
        {"X-QW-Api-Key", api_key}
    };
    // 将城市名转换为经纬度
    std::string geo_body = co_await https_->get(
        api_host,
        "/geo/v2/city/lookup?location=" + url_encode(location),
        headers);
    auto geo_root = boost::json::parse(geo_body).as_object();
    if(!geo_root.contains("location") ||
       !geo_root["location"].is_array() ||
       geo_root["location"].as_array().empty()){
        throw std::runtime_error("未找到城市: " + location);
    }
    auto loc = geo_root["location"].as_array()[0].as_object();
    std::string lat(loc["lat"].as_string());
    std::string lon(loc["lon"].as_string());
    // days为0获取实时天气
    if(days == 0){
        std::string weather_body = co_await https_->get(
          api_host,
          "/weather/v1/current/" + lat + '/' + lon,
          headers);
        auto weather_root = boost::json::parse(weather_body).as_object();
        if(!weather_root.contains("condition") || !weather_root.contains("temperature")){
            throw std::runtime_error("天气接口返回格式错误");
        }
        // 接收数据
        std::string condition(weather_root["condition"].as_object()["text"].as_string());
        double temperature = weather_root["temperature"].as_object()["value"].as_double();
        double feelsLike = weather_root["feelsLike"].as_object()["value"].as_double();
        double humidity = weather_root["humidity"].as_double();
        boost::json::object result;
        result["condition"] = condition;
        result["temperature"] = temperature;
        result["feelsLike"] = feelsLike;
        result["humidity"] = humidity;
        co_return std::move(result);
    }
    std::string weather_body = co_await https_->get(
        api_host,
        "/weather/v1/daily/" + lat + '/' + lon + "?days=" + std::to_string(days),
        headers);
    auto weather_root = boost::json::parse(weather_body).as_object()["days"].as_array()[0].as_object()["daytime"].as_object();
    if(!weather_root.contains("temperatureMax") || !weather_root.contains("condition")){
        throw std::runtime_error("天气接口返回格式错误");
    }
    std::string condition(weather_root["condition"].as_object()["text"].as_string());
    double temperatureMax = weather_root["temperatureMax"].as_object()["value"].as_double();
    double temperatureMin = weather_root["temperatureMin"].as_object()["value"].as_double();
    double humidity = weather_root["humidity"].as_double();
    boost::json::object result;
    result["condition"] = condition;
    result["temperatureMax"] = temperatureMax;
    result["temperatureMin"] = temperatureMin;
    result["humidity"] = humidity;
    co_return std::move(result);
}

std::string CalculatorTool::get_name() const{
    return "calculate";
}

std::string CalculatorTool::get_description() const{
    return "执行数学计算，支持加减乘除、幂运算、取模等";
}

std::vector<ToolParameter> CalculatorTool::get_parameters() const{
    ToolParameter expression;
    expression.name = "expression";
    expression.type = "string";
    expression.description = "数学表达式，如：2+3*4、sqrt(16)、2^10等";
    expression.required = true;
    return {expression};
}

boost::asio::awaitable<ToolResult> CalculatorTool::execute(const boost::json::value& arguements, const ToolContext& context){
    auto start = std::chrono::steady_clock::now();
    if(!validate_arguments(arguements)){
        co_return make_result<ToolResult>(false, nullptr, "参数校验失败", start);
    }
    std::string expression = get_string_or(arguements, "expression", "");
    if(!validate_expression(expression)){
        co_return make_result<ToolResult>(false, nullptr, "表达式为空或过长(128字符内)", start);
    }
    exprtk::expression<double> expr;
    exprtk::parser<double> parser;
    if(!parser.compile(expression, expr)){
        co_return make_result<ToolResult>(false, nullptr, "表达式编译错误: " + parser.error(), start);
    }
    double value = expr.value();
    if(std::isnan(value) || std::isinf(value)){
        co_return make_result<ToolResult>(false, nullptr, "计算结果无效", start);
    }
    boost::json::object result;
    result["expression"] = expression;
    result["value"] = value;
    co_return make_result<ToolResult>(true, result, "", start);
}

bool CalculatorTool::validate_expression(const std::string& expression){
    if(expression.empty() || expression.size() > 128){
        return false;
    }
    return true;
}

std::string TimeTool::get_name() const{
    return "get_current_time";
}

std::string TimeTool::get_description() const{
    return "获取当前时间，支持指定时区和格式";
}

std::vector<ToolParameter> TimeTool::get_parameters() const{
    ToolParameter timezone;
    timezone.name = "timezone";
    timezone.type = "string";
    timezone.description = "时区，如：Asia/Shanghai、UTC、America/New_York";
    timezone.required = false;
    timezone.default_value = "Asia/Shanghai";
    ToolParameter format;
    format.name = "format";
    format.type = "string";
    format.description = "时间格式";
    format.required = false;
    format.default_value = "YYYY-MM-DD HH:mm:ss";
    format.enum_values = {
        "YYYY-MM-DD HH:mm:ss",
        "HH:mm:ss",
        "YYYY年MM月DD日"
    };
    return {timezone, format};
}

boost::asio::awaitable<ToolResult> TimeTool::execute(const boost::json::value& arguements, const ToolContext& context){
    auto start = std::chrono::steady_clock::now();
    if(!validate_arguments(arguements)){
        co_return make_result<ToolResult>(false, nullptr, "参数校验失败", start);
    }
    std::string timezone = get_string_or(arguements, "timezone", "Asia/Shanghai");
    std::string format = get_string_or(arguements, "format", "YYYY-MM-DD HH:mm:ss");
    // 占位替换
    std::string fmt = format;
    auto replace_all = [](std::string& s, const std::string& from, const std::string& to){
        size_t pos = 0;
        while((pos = s.find(from, pos)) != std::string::npos){
            s.replace(pos, from.size(), to);
            pos += to.size();
        }
    };
    replace_all(fmt, "YYYY", "%Y");
    replace_all(fmt, "MM", "%m");
    replace_all(fmt, "DD", "%d");
    replace_all(fmt, "HH", "%H");
    replace_all(fmt, "mm", "%M");
    replace_all(fmt, "ss", "%S");
    // 常见时区偏移（小时）
    static const std::map<std::string, int> tz_offsets = {
        {"UTC", 0},
        {"Asia/Shanghai", 8},
        {"Asia/Tokyo", 9},
        {"Asia/Singapore", 8},
        {"Europe/London", 0},
        {"America/New_York", -5},
        {"America/Los_Angeles", -8}
    };
    auto it = tz_offsets.find(timezone);
    if(it == tz_offsets.end()){
        co_return make_result<ToolResult>(false, nullptr, "不支持的时区: " + timezone, start);
    }
    // 先转UTC再计算偏移
    std::time_t now = std::time(nullptr);
    now += static_cast<std::time_t>(it->second) * 3600;
    std::tm tm_buf{};
#ifdef _WIN32
    gmtime_s(&tm_buf, &now);
#else
    gmtime_r(&now, &tm_buf);
#endif
    char buf[128];
    std::strftime(buf, sizeof(buf), fmt.c_str(), &tm_buf);
    boost::json::object result;
    result["timezone"] = timezone;
    result["format"] = format;
    result["time"] = buf;
    co_return make_result<ToolResult>(true, result, "", start);
}