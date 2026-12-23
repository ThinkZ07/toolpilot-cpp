#pragma once
#include <boost/asio.hpp>
#include <boost/asio/awaitable.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/asio/ssl/host_name_verification.hpp>
#include <boost/asio/this_coro.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <openssl/ssl.h>
#include<string>
#include<map>

class AsyncHttpsClient{
public:
    AsyncHttpsClient() : ctx_(boost::asio::ssl::context::tlsv12_client){
        ctx_.set_default_verify_paths();
    }
    // 返回 2xx 响应体（已做 gzip 解压）；非 2xx 或网络错误抛异常
    boost::asio::awaitable<std::string> request(
        boost::beast::http::verb method,
        const std::string& host,
        const std::string& target,
        const std::string& body = {},
        const std::map<std::string, std::string>& headers = {},
        const std::string& content_type = "application/json"
    );
    // 协程 GET 请求
    boost::asio::awaitable<std::string> get(
        const std::string& host,
        const std::string& target,
        const std::map<std::string, std::string>& headers = {}
    );
    // 协程 POST 请求
    boost::asio::awaitable<std::string> post(
        const std::string& host,
        const std::string& target,
        const std::string& body,
        const std::map<std::string, std::string>& headers = {},
        const std::string& content_type = "application/json"
    );
private:
    boost::asio::ssl::context ctx_;
};