#include<chrono>
#include<ctime>
#include"llm_client.h"
#include"utils.h"

std::string LLMClient::simulate_llm_response(const std::vector<std::pair<std::string, std::string>>& messages){
    // 获取最后一条用户消息
    std::string last_message;
    for (auto it = messages.rbegin(); it != messages.rend(); ++it) {
        if (it->first == "user") {
            last_message = it->second;
            break;
        }
    }
        
    // 模拟 LLM 理解（实际 LLM 会基于语义理解）
    if (last_message.find("你好") != std::string::npos ||
        last_message.find("hello") != std::string::npos) {
        return "你好！我是基于 LLM 的 AI 助手。";
    }
        
    if (last_message.find("天气") != std::string::npos) {
        return "我可以通过调用工具来查询天气。";
    }
        
    if (last_message.find("时间") != std::string::npos ||
        last_message.find("几点") != std::string::npos) {
        auto now = std::chrono::system_clock::now();
        std::time_t t = std::chrono::system_clock::to_time_t(now);
        std::tm tm_buf{};
    #ifdef _WIN32
        localtime_s(&tm_buf, &t);
    #else
        localtime_r(&t, &tm_buf);
    #endif
        char buf[100];
        std::strftime(buf, sizeof(buf), "现在是 %Y-%m-%d %H:%M:%S", &tm_buf);
        return std::string(buf) + "\n\n（这是通过代码获取的，但 LLM 理解了你的意图）";
    }
        
    return "我理解你想说：\"" + last_message + "\"\n\n"
            "作为 LLM，我能理解你的语义，而不只是匹配关键词。\n"
            "你可以问我任何问题，比如：\n"
            "- 今天天气如何\n"
            "- 你能做什么\n";
}

boost::asio::awaitable<LLMResponse> LLMClient::chat(const boost::json::array& message, const boost::json::array& tools){
    if(api_key_.empty()){
        throw std::runtime_error("DEEPSEEK_API_KEY 未配置");
    }
    if(!https_){
        throw std::runtime_error("AsyncHttpsClient 未初始化");
    }
    boost::json::object req_body;
    req_body["model"] = "deepseek-flash";
    req_body["messages"] = std::move(message);
    req_body["thinking"] = boost::json::object{{"type", "enabled"}};
    req_body["reasoning_effort"] = "high";
    req_body["stream"] = false;
    if(!tools.empty()){
        req_body["tools"] = std::move(tools);
        req_body["tool_choice"] = "auto";
    }
    std::map<std::string, std::string> headers = {
        {"Authorization", "Bearer " + api_key_}
    };
    std::string resp_str = co_await https_->post(
        "api.deepseek.com",
        "/chat/completions",
        boost::json::serialize(req_body),
        std::move(headers));
    auto resp_json = boost::json::parse(resp_str).as_object();
    if(!resp_json.contains("choices") || !resp_json["choices"].is_array() || resp_json["choices"].as_array().empty()){
        throw std::runtime_error("DeepSeek 响应缺少 choices");
    }
    auto& msg = resp_json["choices"].as_array()[0].as_object()["message"].as_object();
    LLMResponse result;
    if(msg.contains("content") && msg["content"].is_string()){
        result.content = std::string(msg["content"].as_string());
    }
    if(msg.contains("tool_calls") && msg["tool_calls"].is_array()){
        for(const auto& tc : msg["tool_calls"].as_array()){
            const auto& tc_obj = tc.as_object();
            const auto& func = tc_obj.at("function").as_object();
            ToolCall call;
            call.id = std::string(tc_obj.at("id").as_string());
            call.name = std::string(func.at("name").as_string());
            call.arguments = std::string(func.at("arguments").as_string());
            result.tool_calls.push_back(std::move(call));
        }
    }
    co_return result;
}