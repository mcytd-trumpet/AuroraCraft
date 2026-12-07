cmake_minimum_required(VERSION 3.22)
project(aurora C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -O2 -ffast-math -fno-exceptions -Wall -Wextra -Wno-unused-parameter")

add_library(aurora SHARED
        src/util.c
        src/gfx.c
        src/world.c
        src/player.c
        src/skin.c
        src/hud.c
        src/raster.c
        src/net.c
        src/engine.c)

target_link_libraries(aurora GLESv3 android log z m)
