cmake_minimum_required(VERSION 3.16)
project(engine_monitor LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Qt 的 moc/uic/rcc 自动处理
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

# Homebrew Qt 的 CMake 包路径
set(CMAKE_PREFIX_PATH "/opt/homebrew/opt/qt")

find_package(Qt6 REQUIRED COMPONENTS Widgets)

add_executable(engine_monitor
    main.cpp
)

target_link_libraries(engine_monitor PRIVATE Qt6::Widgets)
