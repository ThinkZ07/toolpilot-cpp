#include<random>
#include"chat_engine.h"
#include"llm_client.h"

//======================================================================
// 会话管理器
//======================================================================
std::string SessionManager::generate_session_id(){
    // 随机数引擎
    static thread_local std::mt19937 rng_(std::random_device{}());
    static thread_local std::uniform_int_distribution<int> dist(0, 15);
    // 16进制表
    const char* hex = "0123456789abcdef";
    // 生成32位16进制session_id
    std::string sid;
    for(int i = 0; i < 32; i++){
        sid += hex[dist(rng_)];
    }
    return sid;
}

std::shared_ptr<ChatContext> SessionManager::get_or_create_session(const std::string& session_id, boost::asio::any_io_executor ex){
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = sessions_.find(session_id);
    // session_id存在
    if(it != sessions_.end()){
        // 更新最后一次会话的时间
        it->second->last_time = std::chrono::steady_clock::now();
        return it->second;
    }
    // id不存在
    auto ctx = std::make_shared<ChatContext>(std::move(ex));
    ctx->session_id = session_id;
    sessions_[session_id] = ctx;
    return ctx;
}

void SessionManager::cleanup_expired(std::chrono::seconds ttl){
    const auto now = std::chrono::steady_clock::now();
    std::lock_guard<std::mutex> lock(mutex_);
    for(auto it = sessions_.begin(); it != sessions_.end();){
        if(now - it->second->last_time > ttl){
            sessions_.erase(it);
        }
        else it++;
    }
}

size_t SessionManager::session_count() const{
    std::lock_guard<std::mutex> lock(mutex_);
    return sessions_.size();
}

std::string ChatEngine::get_api_key(){
    const char* key = std::getenv("DEEPSEEK_API_KEY");
    return key ? key : "";
}

boost::asio::awaitable<std::string> ChatEngine::process(const std::string& input, ChatContext& ctx){
    // 调用方已经在 ctx.strand 上串行，这里不需要加锁
    ctx.message_count++;
    const std::string system_prompt =
        "你是 ThinkZ AI 助手。可以调用 get_weather、calculate、get_current_time 三个工具。"
        "需要实时数据或精确计算时调用工具，不要凭记忆编造。";
    // ---------- 无 API_KEY：走模拟模式 ----------
    if(!llm_.is_configured()){
        //构建消息历史
        std::vector<std::pair<std::string, std::string>> messages;
        messages.push_back({"system", system_prompt});
        for(const auto& [role, content] : ctx.history){
            messages.push_back({role, content});
        }
        messages.push_back({"user", input});
        // 调用llm
        std::string reply = llm_.complete(messages);
        // 保存到历史
        ctx.history.push_back({"user", input});
        ctx.history.push_back({"assistant", reply});
        // 限制历史长度
        if(ctx.history.size() > 20){
            ctx.history.erase(ctx.history.begin(), ctx.history.begin() + 2);
        }
        co_return reply;
    }
    // ---------- 有 API_KEY：真实 LLM + 工具调用 ----------
    boost::json::array messages;
    messages.push_back(boost::json::object{
        {"role", "system"},
        {"content", system_prompt}
    });
    for(const auto& [role, content] : ctx.history){
        messages.push_back(boost::json::object{
            {"role", role},
            {"content", content}
        });
    }
    messages.push_back(boost::json::object{
        {"role", "user"},
        {"content", input}
    });
    const auto tool_schema = tools_.get_all_schemas();
    const int MAX_ITER = 5;
    try{
        for(int iter = 0; iter < MAX_ITER; iter++){
            LLMResponse resp = co_await llm_.chat(messages, tool_schema);
            // 无工具调用
            if(!resp.has_tool_calls()){
                ctx.history.push_back({"user", input});
                ctx.history.push_back({"assistant", resp.content});
                if(ctx.history.size() > 20){
                ctx.history.erase(ctx.history.begin(), ctx.history.begin() + 2);
                }
                co_return resp.content;
            }
            // 把 assistant 的 tool_calls 消息加回历史
            boost::json::object assistant_msg;
            assistant_msg["role"] = "assistant";
            if(!resp.content.empty()){
                assistant_msg["content"] = resp.content;
            }
            else assistant_msg["content"] = nullptr;
            boost::json::array tc_arr;
            for(const auto& tc : resp.tool_calls){
                tc_arr.push_back(boost::json::object{
                    {"id", tc.id},
                    {"type", "function"},
                    {"function",{
                        {"name", tc.name},
                        {"arguments", tc.arguments}
                    }}
                });
            }
            assistant_msg["tool_calls"] = std::move(tc_arr);
            messages.push_back(boost::json::value(std::move(assistant_msg)));
            // 逐个执行工具，把结果作为 role=tool 消息追加
            for(const auto& tc : resp.tool_calls){
                boost::json::value arg;
                try{
                    arg = boost::json::parse(tc.arguments);
                }
                catch(const std::exception& e){
                    arg = boost::json::object{};
                }
                ToolContext tool_ctx;
                tool_ctx.session_id = ctx.session_id;
                ToolResult tr = co_await tools_.execute(tc.name, arg, tool_ctx);
                boost::json::object tr_obj;
                tr_obj["success"] = tr.success;
                if(tr.success){
                    tr_obj["data"] = tr.data;
                }
                else tr_obj["error"] = tr.error_message;
                boost::json::object tool_msg;
                tool_msg["role"] = "tool";
                tool_msg["tool_call_id"] = tc.id;
                tool_msg["content"] = boost::json::serialize(tr_obj);
                messages.push_back(boost::json::value(std::move(tool_msg)));
            }
        }
        co_return "工具调用次数超过上限，请简化问题后重试。";
    }
    catch(const std::exception& e){
        co_return std::string("LLM 调用失败: ") + e.what();
    }
}

std::string ChatEngine::get_welcome_message(){
    return "欢迎来到 ThinkZ Project 平台\n\n"
           "我可以调用工具：\n"
           "- 查询天气（和风天气）\n"
           "- 数学计算（ExprTk）\n"
           "- 获取当前时间（多时区）\n\n"
           "试试问：北京现在天气怎么样？\n"
           "或者：123 * 456 等于多少？";
}