cmake_minimum_required(VERSION 4.2)
project(michaleqdb)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(OpenGL REQUIRED)
find_package(PkgConfig REQUIRED)

pkg_check_modules(SDL3 REQUIRED sdl3)
pkg_check_modules(MARIADB REQUIRED mariadb)
pkg_check_modules(LIBSECRET REQUIRED libsecret-1)

include(FetchContent)
FetchContent_Declare(
        imgui
        GIT_REPOSITORY  https://github.com/ocornut/imgui
        GIT_TAG         v1.93.1
)
FetchContent_MakeAvailable(imgui)

add_library(imgui_lib STATIC
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_demo.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
        ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)

target_include_directories(imgui_lib PUBLIC
        ${imgui_SOURCE_DIR}
        ${imgui_SOURCE_DIR}/backends
        ${SDL3_INCLUDE_DIRS}
)

add_executable(michaleqdb src/main.cpp
        inc/main.h
        src/db_mysql.cpp
        inc/db_mysql.h
        inc/queries.h
        inc/tablegui.h
        src/tablegui.cpp
        inc/config.h
        inc/keyring.h
        src/keyring.cpp
        src/gui_logic.cpp
        inc/util.h
        src/util.cpp
)

target_include_directories(${PROJECT_NAME} PRIVATE
        ${SDL3_INCLUDE_DIRS}
        ${MARIADB_INCLUDE_DIRS}
        ${LIBSECRET_INCLUDE_DIRS}
        inc
)

target_link_libraries(${PROJECT_NAME} PRIVATE
        imgui_lib
        OpenGL::GL
        ${SDL3_LIBRARIES}
        ${MARIADB_LIBRARIES}
        ${LIBSECRET_LIBRARIES}
)