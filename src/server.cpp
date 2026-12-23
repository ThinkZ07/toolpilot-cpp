#include<boost/json.hpp>
#include<sstream>
#include<iostream>
#include<memory>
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
namespace{
void parse_query_string(const std::string& qs, std::map<std::string, std::string>& params){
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
Request to_request(const boost::beast::http::request<boost::beast::http::string_body>& src){
    Request req;
    req.method = std::string(src.method_string());
    req.version = src.version() == 1 ? "HTTP/1.1" : "HTTP/1.0";
    std::string target = std::string(src.target());
    size_t query_pos = target.find('?');
    if(query_pos != std::string::npos){
        req.path = target.substr(0, query_pos);
        req.query_string = target.substr(query_pos + 1);
        parse_query_string(req.query_string, req.query_params);
    }
    else req.path = target;
    for(const auto& field : src){
        req.headers[std::string(field.name_string())] = std::string(field.value());
    }
    req.body = src.body();
    return req;
}
Response make_error(boost::beast::http::status status, const std::string& message){
    boost::json::object obj;
    obj["error"] = message;
    return Response{status, boost::json::serialize(obj)};
}
}   //namespace

//======================================================================
// 路由匹配
//======================================================================
void Router::add_route(const std::string& method, const std::string& path, Handler handler){
    Route route;
    route.method = method;
    route.handler = std::move(handler);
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
    route.regex = std::move(route.path);
    // 加到路由集合
    routes_.push_back(std::move(route));
}

std::optional<RouteMatch> Router::match(const std::string& method, const std::string& path) const{
    for(const auto& route : routes_){
        if(route.method != "*" && route.method != method){
            continue;
        }
        std::smatch match;
        if(std::regex_match(path, match, route.regex)){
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
void Session::start(){
    auto self = shared_from_this();
    boost::asio::co_spawn(stream_.get_executor(),
        [self]() -> boost::asio::awaitable<void>{
            co_await self->run();
        },
        [](std::exception_ptr ep){
            if(!ep) return;
            try{
                std::rethrow_exception(ep);
            }catch(std::exception& e){
                std::cerr << "[session] " << e.what() << "\n";
            }
        });
}

boost::asio::awaitable<void> Session::run(){
    for(;;){
        boost::beast::http::request_parser<boost::beast::http::string_body> parser;
        parser.body_limit(1024 * 1024);
        parser.header_limit(16 * 1024);
        // 异步读请求
        boost::system::error_code ec;
        stream_.expires_after(std::chrono::seconds(30));
        co_await boost::beast::http::async_read(
            stream_, buffer_, parser,
            boost::asio::redirect_error(boost::asio::use_awaitable, ec));
        if(ec){
            if(ec != boost::beast::http::error::end_of_stream &&
               ec != boost::asio::error::eof &&
               ec != boost::asio::error::operation_aborted){
                std::cerr << "[session] read: " << ec.what() << "\n";
            }
            break;
        }
        auto http_req = parser.release();
        Request req = to_request(http_req);
        // 路由匹配与异步handler
        Response hr;
        try{
            auto match = router_.match(req.method, req.path);
            if(!match){
                hr = make_error(boost::beast::http::status::not_found, "Not Found");
            }
            else{
                hr = co_await match->handler(req);
            }
        }catch(std::exception& e){
            hr = make_error(boost::beast::http::status::internal_server_error, e.what());
        }
        // 构造响应
        boost::beast::http::response<boost::beast::http::string_body> res{
            hr.status, http_req.version()};
        res.set(boost::beast::http::field::content_type, hr.content_type);
        res.set(boost::beast::http::field::server, "ThinkZ");
        res.keep_alive(http_req.keep_alive());
        res.body() = std::move(hr.body);
        res.prepare_payload();
        // 异步写响应
        stream_.expires_after(std::chrono::seconds(30));
        co_await boost::beast::http::async_write(stream_, res, boost::asio::redirect_error(boost::asio::use_awaitable, ec));
        if(ec || !res.keep_alive()) break;
    }
    boost::system::error_code close_ec;
    stream_.socket().shutdown(boost::asio::ip::tcp::socket::shutdown_both, close_ec);
    stream_.socket().close(close_ec);
}

void Server::start(){
    auto self = shared_from_this();
    boost::asio::co_spawn(
        acceptor_.get_executor(),
        [self]() -> boost::asio::awaitable<void>{
            co_await self->listen();
        },
        boost::asio::detached);
    boost::asio::co_spawn(
        acceptor_.get_executor(),
        [self]() -> boost::asio::awaitable<void>{
            co_await self->cleanup_sessions(std::chrono::minutes(5),
                                            std::chrono::minutes(30));
        },
        boost::asio::detached);
}

boost::asio::awaitable<void> Server::listen(){
    for(;;){
        boost::system::error_code ec;
        auto socket = co_await acceptor_.async_accept(
            boost::asio::redirect_error(boost::asio::use_awaitable, ec));
        if(ec){
            if(ec == boost::asio::error::operation_aborted) break;
            std::cerr << "[server] accept: " << ec.what() << "\n";
            boost::asio::steady_timer timer(acceptor_.get_executor());
            timer.expires_after(std::chrono::milliseconds(200));
            co_await timer.async_wait(boost::asio::use_awaitable);
            continue;
        }
        std::make_shared<Session>(
            boost::beast::tcp_stream(std::move(socket)), router_)->start();
    }
}

boost::asio::awaitable<void> Server::cleanup_sessions(std::chrono::seconds interval, std::chrono::seconds ttl){
    boost::asio::steady_timer timer(acceptor_.get_executor());
    for(;;){
        timer.expires_after(interval);
        co_await timer.async_wait(boost::asio::use_awaitable);
        sessions_.cleanup_expired(ttl);
    }
}
//======================================================================
// Handler
//======================================================================
boost::asio::awaitable<Response> Server::handle_chat(const Request& req){
    std::string message;
    std::string session_id;
    bool parse_ok = true;
    std::string parse_err;
    try{
        boost::json::value jv = boost::json::parse(req.body);
        if(!jv.is_object()){
            throw std::runtime_error("请求体必须是 JSON 对象");
        }
        // 将json对象转换为c++对象
        auto& obj = jv.as_object();
        if(!obj.contains("message") || !obj["message"].is_string()){
            throw std::runtime_error("缺少字符串字段 message");
        }
        message = std::string(obj["message"].as_string());
        if(obj.contains("session_id")){
            if(!obj["session_id"].is_string()){
                throw std::runtime_error("session_id 必须是字符串");
            }
            session_id = std::string(obj["session_id"].as_string());
            if(session_id.empty()){
                session_id = sessions_.generate_session_id();
            }
            if(session_id.size() > 128){
                throw std::runtime_error("session_id 过长");
            }
        }
        else{
            session_id = sessions_.generate_session_id();
        }
    }catch(std::exception& e){
        parse_ok = false;
        parse_err = e.what();
    }
    if(!parse_ok){
        co_return make_error(boost::beast::http::status::bad_request, parse_err);
    }
    // 获取上下文
    auto ctx = sessions_.get_or_create_session(session_id, co_await boost::asio::this_coro::executor);
    // 同一 session 的所有请求在 ctx->strand 上串行，不同 session 互不阻塞
    std::string body = co_await boost::asio::co_spawn(
        ctx->strand,
        [this, ctx, session_id, message]() -> boost::asio::awaitable<std::string>{
            std::string reply = co_await ai_.process(message, *ctx);
            boost::json::object result;
            result["session_id"] = session_id;
            result["reply"] = reply;
            result["message_count"] = ctx->message_count;
            result["llm_mode"] = ai_.is_llm_configured() ? "deepseek" : "simulation";
            co_return boost::json::serialize(result);
        },
        boost::asio::use_awaitable);
    co_return Response{boost::beast::http::status::ok, std::move(body)};
}

Response Server::handle_help() const{
    boost::json::object info;
    info["endpoints"] = boost::json::array({
        boost::json::object({{"path", "/chat"}, {"method", "POST"}, {"params", "message, session_id(optional)"}}),
        boost::json::object({{"path", "/health"}, {"method", "GET"}})
    });
    return Response{boost::beast::http::status::ok, boost::json::serialize(info)};
}

Response Server::handle_health() const{
    std::string response;
    boost::json::object health;
    health["status"] = "healthy";
    health["feature"] = "llm";
    health["llm_configured"] = ai_.is_llm_configured();
    health["active_sessions"] = static_cast<int>(sessions_.session_count());
    return Response{boost::beast::http::status::ok, boost::json::serialize(health)};
}