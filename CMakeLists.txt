cmake_minimum_required(VERSION 3.20)
project(cpp_url_shortener LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

# Crow HTTP framework
FetchContent_Declare(
    Crow
    GIT_REPOSITORY https://github.com/CrowCpp/Crow.git
    GIT_TAG v1.2.1
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(Crow)

# Dependencies
find_package(nlohmann_json 3.2.0 REQUIRED)
find_package(PkgConfig REQUIRED)

pkg_check_modules(PQXX REQUIRED IMPORTED_TARGET libpqxx)
pkg_check_modules(HIREDIS REQUIRED IMPORTED_TARGET hiredis)

# Main application
add_executable(url-shortener
    src/main.cpp
    src/database.cpp
    src/redis_cache.cpp
    src/base62.cpp
    src/validation.cpp
)

target_include_directories(url-shortener PRIVATE include)

target_link_libraries(url-shortener PRIVATE
    Crow::Crow
    nlohmann_json::nlohmann_json
    PkgConfig::PQXX
    PkgConfig::HIREDIS
)

target_compile_options(url-shortener PRIVATE
    -Wall -Wextra -Wpedantic
)

# Unit testing
include(CTest)

if(BUILD_TESTING)
    FetchContent_Declare(
        googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG v1.15.2
        GIT_SHALLOW TRUE
    )

    FetchContent_MakeAvailable(googletest)

    enable_testing()

    add_executable(unit_tests
        tests/test_base62.cpp
        tests/test_validation.cpp
        src/base62.cpp
        src/validation.cpp
    )

    target_include_directories(unit_tests PRIVATE include)

    target_link_libraries(unit_tests PRIVATE
        GTest::gtest_main
    )

    include(GoogleTest)
    gtest_discover_tests(unit_tests)
endif()
