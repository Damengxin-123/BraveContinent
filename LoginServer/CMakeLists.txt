cmake_minimum_required(VERSION 3.22)
project(BraveContinentLogin LANGUAGES CXX)

include(FetchContent)
# 固定 HTTP 实现和校验值，登录服务无需依赖虚幻引擎。
FetchContent_Declare(httplib
    URL https://codeload.github.com/yhirose/cpp-httplib/tar.gz/refs/tags/v0.67.0
    URL_HASH SHA256=BE711DDAF7A3655D8F23AA5655709250B24D247AEDD4B2629989D18B6164E5BE
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR 未使用的构建入口
)
FetchContent_MakeAvailable(httplib)

# 使用固定版本的头文件解析现有 UE JSON 角色档。
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/include/nlohmann")
file(DOWNLOAD
    https://raw.githubusercontent.com/nlohmann/json/v3.12.0/single_include/nlohmann/json.hpp
    "${CMAKE_CURRENT_BINARY_DIR}/include/nlohmann/json.hpp"
    EXPECTED_HASH SHA256=AAF127C04CB31C406E5B04A63F1AE89369FCCDE6D8FA7CDDA1ED4F32DFC5DE63
    TLS_VERIFY ON
)

add_executable(BraveContinentLogin main.cpp)
target_compile_features(BraveContinentLogin PRIVATE cxx_std_17)
target_include_directories(BraveContinentLogin SYSTEM PRIVATE "${httplib_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/include")
find_package(Threads REQUIRED)
target_link_libraries(BraveContinentLogin PRIVATE Threads::Threads)

if(WIN32)
    target_compile_definitions(BraveContinentLogin PRIVATE _WIN32_WINNT=0x0A00 NOMINMAX)
    target_link_libraries(BraveContinentLogin PRIVATE ws2_32 bcrypt winsqlite3)
else()
    find_package(SQLite3 REQUIRED)
    find_package(OpenSSL REQUIRED)
    target_link_libraries(BraveContinentLogin PRIVATE SQLite::SQLite3 OpenSSL::Crypto)
endif()
if(MSVC)
    target_compile_options(BraveContinentLogin PRIVATE /utf-8 /W4)
endif()
