#pragma once
#include<boost/asio.hpp>
#include<boost/asio/thread_pool.hpp>
#include<boost/asio/awaitable.hpp>
#include<boost/beast/core.hpp>
#include<boost/beast/http.hpp>
#include<string>
#include<map>
#include<optional>
#include<array>
#include<functional>
#include<sstream>
#include<algorithm>
#include<thread>
#include<regex>
#include"chat_engine.h"

//======================================================================
// HTTP解析
// GET /path?name=abc HTTP/1.1\r\n      ← 请求行（方法 路径 版本）
// Host: example.com\r\n                ← 头部字段
// Content-Length: 5\r\n
// \r\n                                 ← 空行，标志头部结束
// hello                                ← 正文（body），长度由 Content-Length 决定
//======================================================================

struct Request{
    // 请求行
    std::string method;           // GET, POST, PUT, DELETE...
    std::string path;             // /api/chat（不含查询参数）
    std::string query_string;     // user=alice&msg=hello
    std::string version;          // HTTP/1.1
    // 请求头（key-value 存储）
    std::map<std::string, std::string> headers;
    // 查询参数（query_params[user]="alice", query_params[msg]="hello"）
    std::map<std::string, std::string> query_params;
    // 请求体(POST)
    std::string body;
    // 获取请求头的便捷方法
    std::string get_header(const std::string& key) const {
        auto it = headers.find(key);
        return it != headers.end() ? it->second : "";
    }
    // 获取查询参数的便捷方法
    std::string get_param(const std::string& key) const {
        auto it = query_params.find(key);
        return it != query_params.end() ? it->second : "";
    }
};

struct Response{
    boost::beast::http::status status = boost::beast::http::status::ok;
    std::string body;
    std::string content_type = "application/json";
};

//======================================================================
// 路由匹配
//======================================================================
// Handler 类型：接收 Request，返回 Response
using Handler = std::function<boost::asio::awaitable<Response>(const Request&)>;

struct RouteMatch {
    Handler handler;
    std::map<std::string, std::string> path_params;
};

class Router {
public:
    // 注册路由
    // method: "GET", "POST", "*"（表示任意方法）
    // path: "/api/chat", "/users/:id"（支持参数）
    void add_route(const std::string& method, const std::string& path, Handler handler);
    // 路由匹配
    // 返回匹配的路由和路径参数
    std::optional<RouteMatch> match(const std::string& method, const std::string& path) const;

private:
    struct Route {
        std::string method;
        std::string path;
        Handler handler;
        std::vector<std::string> param_names;  // 路径参数名
        std::regex regex;
    };
    // 路由集合
    std::vector<Route> routes_;
};

//======================================================================
// 主服务器类
//======================================================================
class Session : public std::enable_shared_from_this<Session>{
public:
    // 构造函数
    Session(boost::beast::tcp_stream stream, Router& router)
        : stream_(std::move(stream)), router_(router){}
    // 开始
    void start();
private:
    boost::asio::awaitable<void> run();
    boost::beast::tcp_stream stream_;
    boost::beast::flat_buffer buffer_;
    Router& router_;

};

class Server : public std::enable_shared_from_this<Server>{
public:
    // 构造函数
    Server(boost::asio::io_context& io, std::uint16_t port) :
        acceptor_(io, boost::asio::ip::tcp::endpoint(boost::asio::ip::tcp::v4(), port)){}
    Router& router(){ return router_; }
    SessionManager& sessions(){ return sessions_; }
    void start();
    boost::asio::awaitable<Response> handle_chat(const Request& req);
    Response handle_help() const;
    Response handle_health() const;
private:
    boost::asio::awaitable<void> listen();
    boost::asio::awaitable<void> cleanup_sessions(std::chrono::seconds intervals, std::chrono::seconds ttl);
    boost::asio::ip::tcp::acceptor acceptor_;
    Router router_;
    SessionManager sessions_;
    ChatEngine ai_;
};