cmake_minimum_required(VERSION 3.20)

# 项目名称
project(ThinkZ_Project VERSION 1.0.0 LANGUAGES CXX)

# ==========================================
# 1. C++ 标准
# ==========================================

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ==========================================
# 2. 查找项目依赖
# ==========================================

find_package(Boost REQUIRED COMPONENTS json)
find_package(OpenSSL REQUIRED)
find_package(ZLIB REQUIRED)
find_package(Threads REQUIRED)

# ==========================================
# 3. 收集源文件
# ==========================================

file(GLOB_RECURSE SRC_LIST CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)

# ==========================================
# 4. 创建可执行文件
# ==========================================

add_executable(server ${SRC_LIST})

# ==========================================
# 5. 头文件目录
# ==========================================

target_include_directories(server
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ==========================================
# 6. 链接依赖
# ==========================================

target_link_libraries(server
    PRIVATE
        Boost::json
        OpenSSL::SSL
        OpenSSL::Crypto
        ZLIB::ZLIB
        Threads::Threads
)

# ==========================================
# 7. 输出目录
# ==========================================

set_target_properties(server PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY
        "${CMAKE_BINARY_DIR}/bin"
)