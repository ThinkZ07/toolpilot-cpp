#include<chrono>
#include"async_https.h"
#include"utils.h"

boost::asio::awaitable<std::string> AsyncHttpsClient::request(
    boost::beast::http::verb method,
    const std::string& host,
    const std::string& target,
    const std::string& body,
    const std::map<std::string, std::string>& headers,
    const std::string& content_type)
{
    auto ex = co_await boost::asio::this_coro::executor;
    boost::asio::ssl::stream<boost::beast::tcp_stream> stream(ex, ctx_);
    if(!SSL_set_tlsext_host_name(stream.native_handle(), host.c_str())){
        throw std::runtime_error("SNI 设置失败");
    }
    stream.set_verify_mode(boost::asio::ssl::verify_peer);
    stream.set_verify_callback(boost::asio::ssl::host_name_verification(host));
    boost::asio::ip::tcp::resolver resolver(ex);
    auto endpoint = co_await resolver.async_resolve(host, "443", boost::asio::use_awaitable);
    auto& tcp = stream.next_layer();
    tcp.expires_after(std::chrono::seconds(10));
    co_await tcp.async_connect(endpoint, boost::asio::use_awaitable);
    tcp.expires_after(std::chrono::seconds(10));
    co_await stream.async_handshake(boost::asio::ssl::stream_base::client, boost::asio::use_awaitable);
    boost::beast::http::request<boost::beast::http::string_body> req{method, target, 11};
    req.set(boost::beast::http::field::host, host);
    req.set(boost::beast::http::field::user_agent, "ThinkZ/1.0");
    req.set(boost::beast::http::field::accept_encoding, "gzip");
    if(!content_type.empty()){
        req.set(boost::beast::http::field::content_type, content_type);
    }
    for(const auto& [k, v] : headers){
        req.set(k, v);
    }
    req.body() = std::move(body);
    if(method == boost::beast::http::verb::post || !req.body().empty()){
        req.prepare_payload();
    }
    boost::beast::flat_buffer buffer;
    boost::beast::http::response_parser<boost::beast::http::string_body> parser;
    parser.body_limit(8 * 1024 * 1024);   // 上游响应上限，防止内存失控
    tcp.expires_after(std::chrono::seconds(60));
    co_await boost::beast::http::async_write(stream, req, boost::asio::use_awaitable);
    tcp.expires_after(std::chrono::seconds(60));
    co_await boost::beast::http::async_read(stream, buffer, parser, boost::asio::use_awaitable);
    boost::beast::http::response<boost::beast::http::string_body> res = parser.release();
    std::string res_body = std::move(res.body());
    if(res[boost::beast::http::field::content_encoding] == "gzip" && !res_body.empty()) {
        res_body = gzip_decompress(res_body);
    }
    if(res.result_int() < 200 || res.result_int() >= 300) {
        throw std::runtime_error("HTTPS 请求失败，HTTP " +
            std::to_string(res.result_int()) + ": " + res_body);
    }
    co_return res_body;
}

boost::asio::awaitable<std::string> AsyncHttpsClient::get(
        const std::string& host,
        const std::string& target,
        const std::map<std::string, std::string>& headers)
{
    co_return co_await request(boost::beast::http::verb::get, host, target, {}, headers, "");
}

boost::asio::awaitable<std::string> AsyncHttpsClient::post(
    const std::string& host,
    const std::string& target,
    const std::string& body,
    const std::map<std::string, std::string>& headers,
    const std::string& content_type)
{
    co_return co_await request(boost::beast::http::verb::post, host, target, body, headers, content_type);
}