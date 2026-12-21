#pragma once
#include<string>
#include<map>
#include<chrono>

// 读取.env文件
void load_dotenv(const std::string& path = ".env");
// URL 解码
std::string url_decode(const std::string& encoded);
// URL 编码
std::string url_encode(const std::string& decoded);
// 去掉字符串首尾的空格和制表符
void trim(std::string& s);
// 将字符串转换成小写字符
std::string to_lower(const std::string& s);
// 服务端回复报文
std::string make_response(const std::string& body, const std::string status = "200 OK");
// 类型校验
bool check_type(const boost::json::value& v, const std::string& type);
// 读取环境变量
std::string get_env_required(const char* name);
// 从对象中获取参数值
std::string get_string_or(const boost::json::value& arguement, const char* key, const std::string& default_value);
// 返回工具执行结果
template<typename Result>
Result make_result(bool ok, boost::json::value data, std::string err, 
                       std::chrono::steady_clock::time_point start){
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    return Result{ok, std::move(data), std::move(err), ms};
}
// 通用 HTTPS GET，返回响应体；非 200 或网络错误抛 std::runtime_error
std::string https_get(const std::string& host, const std::string& target,
                      const std::map<std::string, std::string>& headers = {});
// 通用 HTTPS POST，返回响应体；非 200 或网络错误抛 std::runtime_error
std::string https_post(const std::string& host, const std::string& target, const std::string& body,
                       const std::map<std::string, std::string>& headers = {},
                       const std::string& content_type = "application/json");
// 解压 gzip 数据，失败抛 std::runtime_error
std::string gzip_decompress(const std::string& compressed);