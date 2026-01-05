cmake_minimum_required(VERSION 3.28.3)
project(spiffomatic)

find_package(covent)
find_package(spiffing)
find_package(st-sigslot)
find_package(sentry)
find_package(spdlog)
find_package(nlohmann_json)

set(CMAKE_CXX_STANDARD 20)

add_executable(spiffomatic main.cpp)
target_link_libraries(spiffomatic covent::covent spiffing::spiffing st-sigslot::st-sigslot sentry-native::sentry-native spdlog::spdlog nlohmann_json::nlohmann_json)