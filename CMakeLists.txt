cmake_minimum_required(VERSION 3.10)

project(wecomBot VERSION 1.0.0 LANGUAGES CXX)

# 仅作为顶层项目构建时才补默认构建类型；被 add_subdirectory 引入时不干预父工程
if(CMAKE_SOURCE_DIR STREQUAL(CMAKE_CURRENT_SOURCE_DIR) AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# ── 库：发送层（wecom_bot）+ 聚合层（alert_collector.h，header-only）──
# 集成进你自己的项目：add_subdirectory(wecomBot) 后链接 wecombot 即可
add_library(wecombot STATIC src/wecom_bot.cpp)
target_include_directories(wecombot PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
# 标准要求挂在 target 上且 PUBLIC 传播给消费方，不设置目录级全局变量
target_compile_features(wecombot PUBLIC cxx_std_17)
set_target_properties(wecombot PROPERTIES CXX_EXTENSIONS OFF)
find_package(Threads REQUIRED)
target_link_libraries(wecombot PUBLIC Threads::Threads)

# ── demo：直接编译运行，向群机器人发演示消息 ──
add_executable(wecombot_demo src/main.cpp)
target_link_libraries(wecombot_demo PRIVATE wecombot)
set_target_properties(wecombot_demo PROPERTIES CXX_EXTENSIONS OFF)

# 编译警告只作用于本项目的目标，不外泄给链接本库的消费方
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(wecombot PRIVATE -Wall -Wextra)
    target_compile_options(wecombot_demo PRIVATE -Wall -Wextra)
endif()

# 运行时依赖系统 curl，配置期检查并提示（不阻断构建：发送失败本身 fail-soft）
find_program(CURL_EXECUTABLE curl)
if(NOT CURL_EXECUTABLE)
    message(WARNING "未找到系统 curl：构建不受影响，但运行时发送会失败（只记日志，不崩溃）")
endif()

# 安装规则
install(TARGETS wecombot wecombot_demo
    ARCHIVE DESTINATION lib
    RUNTIME DESTINATION bin
)
install(FILES include/wecom_bot.h include/alert_collector.h DESTINATION include)
