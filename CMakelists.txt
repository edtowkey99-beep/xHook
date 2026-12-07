cmake_minimum_required(VERSION 3.10)
project(reshadenba)

file(GLOB XHOOK_SRC ${CMAKE_SOURCE_DIR}/libxhook/jni/*.c)

add_library(reshadenba SHARED reshade.cpp ${XHOOK_SRC})
target_include_directories(reshadenba PRIVATE ${CMAKE_SOURCE_DIR}/libxhook/jni)
target_compile_options(reshadenba PRIVATE -O2 -fvisibility=hidden)
target_link_libraries(reshadenba EGL GLESv3 log)
