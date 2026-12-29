cmake_minimum_required(VERSION 3.21.0)
project(elfibia VERSION 0.1.0 LANGUAGES C)

add_executable(elfibia draw-ncurses.c elfdecoders.c elfheader.c elfibia.c elfsections.c elfsegments.c)

target_compile_definitions(elfibia PRIVATE ELFIBIA_VERSION="${PROJECT_VERSION}")

target_link_libraries(elfibia PRIVATE ncurses menu elf)

target_compile_options(elfibia PRIVATE -Wall -Wextra)
