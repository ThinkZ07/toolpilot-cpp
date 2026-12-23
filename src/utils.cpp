#include<boost/beast/core.hpp>
#include<boost/beast/http.hpp>
#include<boost/beast/ssl.hpp>
#include<boost/asio/connect.hpp>
#include<boost/asio/ip/tcp.hpp>
#include<boost/asio/ssl/stream.hpp>
#include<boost/json.hpp>
#include<openssl/ssl.h>
#include<zlib.h>
#include<algorithm>
#include<cctype>
#include<stdexcept>
#include<fstream>
#include<cstdlib>
#include"utils.h"

void load_dotenv(const std::string& path){
    std::ifstream f(path);
    if(!f){
        f.open("../.env");
        if(!f) return;
    };
    std::string line;
    while(std::getline(f, line)){
        if(line.empty() || line[0] == '#') continue;
        auto eq = line.find('=');
        if(eq == std::string::npos) continue;
        std::string k = line.substr(0, eq);
        std::string v = line.substr(eq + 1);
        if(!v.empty() && v.back() == '\r') v.pop_back();
        if(!v.empty() && v.front() == '"') v.erase(v.begin());
        if(!v.empty() && v.back() == '"') v.pop_back();
    #ifdef _WIN32
        _putenv_s(k.c_str(), v.c_str());
    #else
        setenv(k.c_str(), v.c_str(), 0);
    #endif
    }
}

std::string url_decode(const std::string& encoded){
    std::string decode;
    for(size_t i = 0; i < encoded.size(); i++){
        if(encoded[i] == '%' && i + 2 < encoded.size()){
            int hex = stoi(encoded.substr(i + 1, 2), nullptr, 16);
            decode += static_cast<char>(hex);
            i += 2;
        }
        else if(encoded[i] == '+'){
            decode += ' ';
        }
        else{
            decode += encoded[i];
        }
    }
    return decode;
}

std::string url_encode(const std::string& decoded){
    const char* hex = "0123456789ABCDEF";
    std::string out;
    for(unsigned char c : decoded){
        if(std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~'){
            out += static_cast<char>(c);
        }
        else{
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 0x0F];
        }
    }
    return out;
}

void trim(std::string& s){
    size_t start = s.find_first_not_of(" \t");
    size_t end = s.find_last_not_of(" \t");
    if(start == std::string::npos){
        s.clear();
    }
    else {
        s = s.substr(start, end - start + 1);
    }
}

std::string to_lower(const std::string& s){
    std::string result = s;
    std::transform(result.begin(), result.end(), result.begin(),
            [](unsigned char c){ return tolower(c); });
    return result;
}

bool check_type(const boost::json::value& v, const std::string& type){
    if (type == "string")  return v.is_string();
    if (type == "integer") return v.is_int64() || v.is_uint64();
    if (type == "number")  return v.is_number();  // int 或 double 都算
    if (type == "boolean") return v.is_bool();
    if (type == "array")   return v.is_array();
    if (type == "object")  return v.is_object();
    return false;  // 未知类型
}

std::string get_env_required(const char* name){
    const char* v = getenv(name);
    if(!v || std::string(v).empty()){
        throw std::runtime_error(std::string("缺少环境变量") + name);
    }
    return std::string(v);
}

std::string get_string_or(const boost::json::value& arguement, const char* key, const std::string& default_value){
    auto it = arguement.as_object().find(key);
    if(it != arguement.as_object().end() && it->value().is_string()){
        return std::string(it->value().as_string());
    }
    return default_value;
}

std::string gzip_decompress(const std::string& compressed){
    z_stream zs{};
    // 16 + MAX_WBITS 表示 gzip 格式（不是 zlib 头）
    if(inflateInit2(&zs, 16 + MAX_WBITS) != Z_OK){
        throw std::runtime_error("zlib inflateInit2 失败");
    }

    zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(compressed.data()));
    zs.avail_in = static_cast<uInt>(compressed.size());

    std::string out;
    char buf[4096];
    int ret;
    do{
        zs.next_out = reinterpret_cast<Bytef*>(buf);
        zs.avail_out = sizeof(buf);
        ret = inflate(&zs, Z_NO_FLUSH);
        if(ret != Z_OK && ret != Z_STREAM_END){
            inflateEnd(&zs);
            throw std::runtime_error("gzip 解压失败");
        }
        out.append(buf, sizeof(buf) - zs.avail_out);
    } while(ret != Z_STREAM_END);

    inflateEnd(&zs);
    return out;
}