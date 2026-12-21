#include<boost/json.hpp>
#include<sstream>
#include<iostream>
#include<regex>
#include"server.h"
#include"utils.h"

//======================================================================
// HTTP解析
// GET /path?name=abc HTTP/1.1\r\n      ← 请求行（方法 路径 版本）
// Host: example.com\r\n                ← 头部字段
// Content-Length: 5\r\n
// \r\n                                 ← 空行，标志头部结束
// hello                                ← 正文（body），长度由 Content-Length 决定
//======================================================================
bool HttpParser::parse(const char* data, size_t length, Request& req){
    buffer_.append(data, length);
    size_t header_end = buffer_.find("\r\n\r\n");
    // 请求头未完全接收
    if(header_end == std::string::npos){
        return false;
    }
    // 解析请求头
    if(!parse_headers(buffer_.substr(0, header_end), req)){
        return false;
    }
    size_t body_start = header_end + 4; // 跳过\r\n\r\n
    auto it = req.headers.find("Content-Length");
    if(it != req.headers.end()){
        size_t content_length = std::stoul(it->second);
        // 请求体未完全接收
        if(buffer_.size() < body_start + content_length){
            return false;
        }
        req.body = buffer_.substr(body_start, content_length);
    }
    buffer_.clear();
    return true;
}

bool HttpParser::parse_headers(const std::string& header_data, Request& req){
    // 处理请求行
    std::istringstream stream(header_data);
    std::string line;
    if(!std::getline(stream, line)){
        return false;
    }
    // 去除尾部空格
    if(!line.empty() && line.back() == '\r'){
        line.pop_back();
    }
    std::istringstream request_line(line);
    // GET /path?name=abc HTTP/1.1
    if(!(request_line >> req.method >> req.path >> req.version)){
        return false;
    }
    // 解析路径 /path?name=abc
    //            ↑      ↑
    //           路径  查询参数
    size_t query_pos = req.path.find('?');
    if(query_pos != std::string::npos){
        req.query_string = req.path.substr(query_pos + 1);
        req.path = req.path.substr(0, query_pos);
        // 解析查询参数
        parse_query_string(req.query_string, req.query_params);
    }
    // 处理头部字段
    // Host: example.com\r\n                ← 头部字段
    // Content-Length: 5\r\n
    // \r\n                                 ← 空行，标志头部结束
    while(getline(stream, line)){
        if(!line.empty() && line.back() == '\r'){
            line.pop_back();
        }
        if(line.empty()) continue;
        size_t colon = line.find(':');
        if(colon != std::string::npos){
            std::string key = line.substr(0, colon);
            std::string value = line.substr(colon + 1);
            trim(value);
            req.headers[key] = value;
        }
    }
    return true;
}

void HttpParser::parse_query_string(const std::string& qs, std::map<std::string, std::string>& params){
    std::istringstream stream(qs);
    std::string pair;
    while(getline(stream, pair, '&')){
        size_t eq = pair.find('=');
        if(eq != std::string::npos){
            std::string key = url_decode(pair.substr(0, eq));
            std::string value = url_decode(pair.substr(eq + 1));
            params[key] = value;
        }
    }
}

//======================================================================
// 路由匹配
//======================================================================
void Router::add_route(const std::string& method, const std::string& path, Handler handler){
    Route route;
    route.method = method;
    route.handler = handler;
    // 解析路径参数（如 /users/:id 中的 :id）
    std::istringstream stream(path);
    std::string segment;
    std::string pattern;
    while(getline(stream, segment, '/')){
        if(segment.empty()) continue;
        // route.path = "/users/([^/]+)"
        if(segment[0] == ':'){
            route.param_names.push_back(segment.substr(1));
            pattern += "/([^/]+)";
        }
        // route.path = "/msg"
        else{
            pattern += '/' + segment;
        }
    }
    route.path = pattern.empty() ? "/" : pattern;
    // 加到路由集合
    routes_.push_back(std::move(route));
}

std::optional<RouteMatch> Router::match(const std::string& method, const std::string& path) const{
    for(const auto& route : routes_){
        if(route.method != "*" && route.method != method){
            continue;
        }
        std::regex route_regex(route.path);
        std::smatch match;
        if(std::regex_match(path, match, route_regex)){
            RouteMatch result;
            result.handler = route.handler;
            // /user/:id ← route.param_name[i]
            // /user/123 ← match[i + 1]
            for(size_t i = 0; i < route.param_names.size(); i++){
                result.path_params[route.param_names[i]] = match[i + 1];
            }
            return result;
        }
    }
    return std::nullopt;
}

//======================================================================
// 主服务器类
//======================================================================
void Session::do_read(){
    // async_read_some：异步读取数据
    // 参数1：socket（数据从哪来）
    // 参数2：缓冲区（数据存到哪）
    // 参数3：回调函数（读完之后做什么）
    auto self = shared_from_this();
    socket_.async_read_some(boost::asio::buffer(buffer_),
        [this, self](boost::system::error_code ec, std::size_t length){
            if(ec){
                // 错误处理：客户端断开、网络错误等
                if (ec == boost::asio::error::eof) {
                    std::cout << "Client disconnected normally\n";
                } else {
                std::cerr << "Read error: " << ec.message() << "\n";
                }
                return;
            }
            if(parser_.parse(buffer_.data(), length, request_)){
                handle_request();
            }
            else{
                do_read();
            }
        });
}

void Session::handle_request(){
    auto match = router_.match(request_.method, request_.path);
    std::string body;
    std::string status = "200 OK";
    if (!match) {
        status = "404 Not Found";
        body = "Not Found\n";
    } 
    else {
        body = match->handler(request_);
        if(body.find("error") != std::string::npos){
            status = "400 Bad Request";
        }
    }
    std::string response = make_response(body, status);
    do_write(response);
}

void Session::do_write(const std::string& response){
    auto self = shared_from_this();
    boost::asio::async_write(socket_, boost::asio::buffer(response),
        [this, self](boost::system::error_code ec, std::size_t length){
            if(ec){
                std::cerr << "Send Error: " << ec.message() << "\n";
                return;
            }
            auto it = request_.headers.find("Connection");
            if(it != request_.headers.end() && it->second == "close"){
                socket_.close();
            }
            else{
                request_ = Request();
                do_read();
            }
        });
}

void Server::do_accept(){
    auto self = shared_from_this();
    auto socket = std::make_shared<boost::asio::ip::tcp::socket>(acceptor_.get_executor());
    acceptor_.async_accept(*socket,
        [self, socket](boost::system::error_code ec){
            if(ec){
                std::cerr << "Accept Error: " << ec.message() << "\n";
            }
            else{
                std::cout << "New Connection Accepted\n";
                std::make_shared<Session>(std::move(*socket), 
                                          self->router_, 
                                          self->sessions_,
                                          self->ai_)->start();
            }
            self->do_accept();
        });
}

//======================================================================
// Handler
//======================================================================
std::string Server::handle_chat(const Request& req){
    std::string response;
    try{
        boost::json::value jv = boost::json::parse(req.body);
        // 将json对象转换为c++对象
        std::string message = std::string(jv.as_object()["message"].as_string());
        std::string session_id;
        if(jv.as_object().contains("session_id")){
            session_id = std::string(jv.as_object()["session_id"].as_string());
        }
        else{
            session_id = sessions_.generate_session_id();
        }
        // 获取上下文
        auto ctx = sessions_.get_or_create_session(session_id);
        // 结果
        std::string reply = ai_.process(message, *ctx);
        boost::json::object result;
        result["session_id"] = session_id;
        result["reply"] = reply;
        result["message_count"] = ctx->message_count;
        result["llm_mode"] = ai_.is_llm_configured() ? "deepseek" : "simulation";
        response = boost::json::serialize(result);
        std::cout << "[Chat] Session: " << session_id.substr(0, 8) << "... "
                  << "Count: " << ctx->message_count << std::endl;
    }
    catch(const std::exception& e){
        response = std::string(R"({"error": ")") + e.what() + "\"}";
    }
    return response;
}

std::string Server::handle_help(){
    std::string response;
    boost::json::object info;
    info["step"] = 5;
    info["title"] = "LLM Integration";
    info["description"] = "接入 LLM 替代规则匹配";
    info["endpoints"] = boost::json::array({
        boost::json::object({{"path", "/chat"}, {"method", "POST"}, {"params", "message, session_id(optional)"}}),
        boost::json::object({{"path", "/health"}, {"method", "GET"}})
    });
    info["improvements"] = boost::json::array({
        "LLM 理解语义",
        "无需预设规则",
        "处理任意输入"
    });
    response = boost::json::serialize(info);
    return response;
}

std::string Server::handle_health(){
    std::string response;
    boost::json::object health;
    health["status"] = "healthy";
    health["step"] = 5;
    health["feature"] = "llm";
    health["llm_configured"] = ai_.is_llm_configured();
    health["active_sessions"] = static_cast<int>(sessions_.session_count());
    response = boost::json::serialize(health);
    return response;
}