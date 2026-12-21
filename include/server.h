#pragma once
#include<boost/asio.hpp>
#include<string>
#include<map>
#include<optional>
#include<array>
#include<functional>
#include<sstream>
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

struct Request {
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

class HttpParser{
public:
    // 解析 HTTP 请求 返回 true 表示解析成功，false 表示数据不完整或格式错误
    bool parse(const char* data, size_t length, Request& req);
private:
    // 解析请求头
    bool parse_headers(const std::string& header_data, Request& req);
    // 解析查询参数
    void parse_query_string(const std::string& qs, std::map<std::string, std::string>& params);
    std::string buffer_;  // 累积的接收数据
};

//======================================================================
// 路由匹配
//======================================================================
// Handler 类型：接收 Request，返回 Response
using Handler = std::function<std::string(const std::optional<Request>&)>;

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
    Session(boost::asio::ip::tcp::socket socket, Router& router, SessionManager& sessions, ChatEngine& ai)
        : socket_(std::move(socket)),
          router_(router),
          sessions_(sessions),
          ai_(ai){}
    // 开始
    void start(){
        do_read();
    }
private:
    // 读取请求
    void do_read();
    // 处理请求
    void handle_request();
    // 回应报文
    void do_write(const std::string& response);
    boost::asio::ip::tcp::socket socket_;
    std::array<char, 8192> buffer_;
    Router& router_;
    HttpParser parser_;
    Request request_;
    SessionManager& sessions_;
    ChatEngine& ai_;
};

class Server : public std::enable_shared_from_this<Server>{
public:
    // 构造函数
    Server(boost::asio::io_context& io, std::uint16_t port)
        : acceptor_(io, boost::asio::ip::tcp::endpoint(boost::asio::ip::tcp::v4(), port)){
            
    };
    Router& router(){ return router_; }
    SessionManager& sessions(){ return sessions_; }
    void start(){ do_accept(); }
    std::string handle_chat(const Request& req);
    std::string handle_help();
    std::string handle_health();
private:
    void do_accept();
    boost::asio::ip::tcp::acceptor acceptor_;
    Router router_;
    SessionManager sessions_;
    ChatEngine ai_;
};