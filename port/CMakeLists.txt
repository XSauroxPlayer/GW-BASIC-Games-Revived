cmake_minimum_required(VERSION 3.20)
project(BasicGames C RC)

set(CMAKE_C_STANDARD 17)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

add_executable(BasicGames WIN32
  src/main.c src/menu.c src/basic.c src/program.c src/number.c src/graphics.c src/music.c src/screen.c src/sound.c
  src/font_cga.c src/app.rc)
target_compile_definitions(BasicGames PRIVATE UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS WIN32_LEAN_AND_MEAN)
target_compile_options(BasicGames PRIVATE $<$<COMPILE_LANGUAGE:C>:/W4 /utf-8 /fp:precise>)
target_link_libraries(BasicGames PRIVATE user32 gdi32 winmm shell32)
