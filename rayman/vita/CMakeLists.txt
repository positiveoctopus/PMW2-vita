# The on-console check (main.c). WORK is the folder arm_build.py and difftest.py worked in:
#   cmake -S rayman/vita -B <work>/vpk -DWORK=<work> && cmake --build <work>/vpk
# The VPK holds compiled code of the game: for one's own console, not for distribution.
cmake_minimum_required(VERSION 3.16)
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(NOT DEFINED ENV{VITASDK})
    message(FATAL_ERROR "VITASDK is not set")
  endif()
  set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
endif()
project(raytest C)
include("${VITASDK}/share/vita.cmake" REQUIRED)
set(WORK "" CACHE PATH "work folder")
file(GLOB GAME "${WORK}/vita/obj/*.o")
if(NOT GAME)
  message(FATAL_ERROR "no objects in ${WORK}/vita/obj: run arm_build.py --target vita")
endif()
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -std=gnu11 -O2 -w -fsigned-char -fno-builtin -ffp-contract=off")
add_executable(raytest main.c ../tools/difftest_rt.c ${WORK}/difftest_gen.c ${WORK}/cases.c ${GAME})
target_include_directories(raytest PRIVATE ../tools)
target_link_libraries(raytest -Wl,--no-enum-size-warning m SceDisplay_stub SceCtrl_stub ScePower_stub)
vita_create_self(raytest.self raytest)
vita_create_vpk(raytest.vpk RAYT00001 raytest.self VERSION 01.00 NAME "Rayman code test"
  FILE sce_sys/icon0.png sce_sys/icon0.png
  FILE sce_sys/pic0.png sce_sys/pic0.png
  FILE sce_sys/livearea/contents/bg.png sce_sys/livearea/contents/bg.png
  FILE sce_sys/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
  FILE sce_sys/livearea/contents/template.xml sce_sys/livearea/contents/template.xml)
