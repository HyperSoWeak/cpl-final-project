cmake_minimum_required(VERSION 3.20)
project(cpl_final_project LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BUILD_TESTS "Build GoogleTest unit tests (requires GTest installed)" ON)

if(MSVC)
    add_compile_options(/W4 /utf-8)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Core library (shared between app and tests; never links gtest)
file(GLOB_RECURSE APP_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
set(LIB_SOURCES ${APP_SOURCES})
list(REMOVE_ITEM LIB_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp")

find_package(Threads REQUIRED)

add_executable(app "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp" ${LIB_SOURCES})
target_include_directories(app PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(app PRIVATE Threads::Threads)

if(BUILD_TESTS)
    enable_testing()
    add_test(NAME AppPersistence COMMAND "${CMAKE_COMMAND}"
        "-DAPP=$<TARGET_FILE:app>" "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/app_persistence.cmake")

    # GoogleTest is only used by the unit test binary.
    find_package(GTest QUIET)
    if(GTest_FOUND)
        file(GLOB_RECURSE TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")
        add_executable(unit_tests ${TEST_SOURCES} ${LIB_SOURCES})
        target_include_directories(unit_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
        target_link_libraries(unit_tests PRIVATE GTest::gtest_main Threads::Threads)
        include(GoogleTest)
        gtest_discover_tests(unit_tests)
    else()
        message(STATUS "GTest not found; skipping unit_tests. Install GTest or pass -DBUILD_TESTS=OFF.")
    endif()
endif()
