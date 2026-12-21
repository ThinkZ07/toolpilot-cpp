#pragma once
#include<boost/json.hpp>
#include<string>
#include<vector>

struct ToolCall {
    std::string id;
    std::string name;
    std::string arguments;   // JSON 字符串
};

struct LLMResponse {
    std::string content;              // 文本回复
    std::vector<ToolCall> tool_calls; // 模型请求的工具调用
    bool has_tool_calls() const { return !tool_calls.empty(); }
};

class LLMClient{
public:
    // 构造函数
    LLMClient(const std::string& api_key) : api_key_(api_key){}
    // 是否配置key
    bool is_configured() const {
        return !api_key_.empty();
    }
    // 模拟模式（无 API_KEY 时用）
    std::string complete(const std::vector<std::pair<std::string, std::string>>& messages) {
        return simulate_llm_response(messages);
    }
    // 真实模式：带工具 schema 请求 LLM
    LLMResponse chat(const boost::json::array& messages, const boost::json::array& tools);
private:
    std::string api_key_;
    // 模拟 LLM 回复
    std::string simulate_llm_response(const std::vector<std::pair<std::string, std::string>>& messages);
};