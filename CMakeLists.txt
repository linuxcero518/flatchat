cmake_minimum_required(VERSION 3.16)
project(flatchat VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CTest)

find_package(PkgConfig REQUIRED)
pkg_check_modules(GTK3 REQUIRED gtk+-3.0)
pkg_check_modules(CURL REQUIRED libcurl)

find_package(nlohmann_json 3.2.0 QUIET)

set(FLATCHAT_CORE_SOURCES
    src/app_config.cpp
    src/chat_history.cpp
    src/context_window.cpp
    src/rate_limiter.cpp
    src/llm_client.cpp
)

add_executable(flatchat
    src/main.cpp
    ${FLATCHAT_CORE_SOURCES}
    src/markdown_renderer.cpp
    src/main_window.cpp
)

target_include_directories(flatchat PRIVATE
    include
    ${GTK3_INCLUDE_DIRS}
    ${CURL_INCLUDE_DIRS}
)

target_compile_options(flatchat PRIVATE
    ${GTK3_CFLAGS_OTHER}
    ${CURL_CFLAGS_OTHER}
    -Wall
    -Wextra
    -Wpedantic
)

target_link_directories(flatchat PRIVATE
    ${GTK3_LIBRARY_DIRS}
    ${CURL_LIBRARY_DIRS}
)

if(nlohmann_json_FOUND)
    target_link_libraries(flatchat PRIVATE nlohmann_json::nlohmann_json)
endif()

target_link_libraries(flatchat PRIVATE
    gtk-3
    gdk-3
    pangocairo-1.0
    pango-1.0
    harfbuzz
    atk-1.0
    cairo-gobject
    cairo
    gdk_pixbuf-2.0
    gio-2.0
    gobject-2.0
    glib-2.0
    curl
)

if(BUILD_TESTING)
    add_executable(flatchat_tests
        tests/test_flatchat.cpp
        ${FLATCHAT_CORE_SOURCES}
    )

    target_include_directories(flatchat_tests PRIVATE
        include
        ${CURL_INCLUDE_DIRS}
    )

    target_compile_options(flatchat_tests PRIVATE
        ${CURL_CFLAGS_OTHER}
        -Wall
        -Wextra
        -Wpedantic
    )

    target_link_directories(flatchat_tests PRIVATE
        ${CURL_LIBRARY_DIRS}
    )

    if(nlohmann_json_FOUND)
        target_link_libraries(flatchat_tests PRIVATE nlohmann_json::nlohmann_json)
    endif()

    target_link_libraries(flatchat_tests PRIVATE
        curl
    )

    add_test(NAME FlatchatCoreTests COMMAND flatchat_tests)
endif()