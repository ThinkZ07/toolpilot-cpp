#pragma once
#include<string>
#include<vector>
#include<chrono>
#include<map>
#include<mutex>
#include<iostream>
#include<memory>
#include<cstdlib>
#include"llm_client.h"
#include"tool.h"

//======================================================================
// 会话上下文
//======================================================================
struct ChatContext {
    std::string session_id;
    std::vector<std::pair<std::string, std::string>> history;
    std::chrono::steady_clock::time_point last_time;
    int message_count = 0;
    
    ChatContext() : last_time(std::chrono::steady_clock::now()) {}
};

//======================================================================
// 会话管理器
//======================================================================
class SessionManager{
public:
    // 生成session_id
    std::string generate_session_id();
    // 获取或创建session_id
    std::shared_ptr<ChatContext> get_or_create_session(const std::string& session_id);
    // 获取session数量
    size_t session_count() const;
private:
    mutable std::mutex mutex_;
    std::map<std::string, std::shared_ptr<ChatContext>> sessions_;
};

//======================================================================
// chat引擎
//======================================================================
class ChatEngine{
public:
    // 构造函数
    ChatEngine() : llm_(get_api_key()){
        tools_.register_tool(std::make_shared<WeatherTool>());
        tools_.register_tool(std::make_shared<CalculatorTool>());
        tools_.register_tool(std::make_shared<TimeTool>());
        if(!llm_.is_configured()){
            std::cerr << "[!]Warning: API_KEY not set, using simulation mode" << std::endl;
        }
    }
    // 处理会话
    std::string process(const std::string& input, ChatContext& ctx);
    // 欢迎
    std::string get_welcome_message();
    // key是否配置
    bool is_llm_configured() const {
        return llm_.is_configured();
    }
private:
    LLMClient llm_;
    ToolManager tools_;
    // 获取KEY
    std::string get_api_key() {
        const char* key = std::getenv("DEEPSEEK_API_KEY");
        return key ? key : "";
    }
};