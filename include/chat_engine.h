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
#include"async_https.h"
#include"tool.h"

//======================================================================
// 会话上下文
//======================================================================
struct ChatContext {
    std::string session_id;
    std::vector<std::pair<std::string, std::string>> history;
    std::chrono::steady_clock::time_point last_time;
    int message_count = 0;
    // 同一 session 的所有处理都通过这个 strand 串行执行
    boost::asio::strand<boost::asio::any_io_executor> strand;

    ChatContext(boost::asio::any_io_executor ex) :
        last_time(std::chrono::steady_clock::now()),
        strand(std::move(ex)){}
};

//======================================================================
// 会话管理器
//======================================================================
class SessionManager{
public:
    // 生成session_id
    std::string generate_session_id();
    // 获取或创建session_id
    std::shared_ptr<ChatContext> get_or_create_session(const std::string& session_id, boost::asio::any_io_executor ex);
    // 清理过期会话
    void cleanup_expired(std::chrono::seconds ttl);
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
    ChatEngine() :
        https_(std::make_shared<AsyncHttpsClient>()),
        llm_(get_api_key(), https_){
        tools_.register_tool(std::make_shared<WeatherTool>(https_));
        tools_.register_tool(std::make_shared<CalculatorTool>());
        tools_.register_tool(std::make_shared<TimeTool>());
        if(!llm_.is_configured()){
            std::cerr << "[!]Warning: DEEPSEEK_API_KEY未设置，将使用模拟模型" << std::endl;
        }
    };
    boost::asio::awaitable<std::string> process(const std::string& input, ChatContext& ctx);
    // 欢迎
    std::string get_welcome_message();
    // key是否配置
    bool is_llm_configured() const {
        return llm_.is_configured();
    }
private:
    // 注意：成员按声明顺序初始化。https_ 必须在 llm_ 之前，
    // 否则 llm_ 构造时拿到的 https_ 还是空的。
    std::shared_ptr<AsyncHttpsClient> https_;
    LLMClient llm_;
    ToolManager tools_;
    // 获取KEY
    static std::string get_api_key();
};