cmake_minimum_required(VERSION 3.16)

project(cosmo_linux VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_executable(cosmo_linux
    src/main.c
    src/ssd1306.c
    src/eyes.c
)

target_include_directories(cosmo_linux PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_definitions(cosmo_linux PRIVATE
    _POSIX_C_SOURCE=200809L
)

target_compile_options(cosmo_linux PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)