cmake_minimum_required(VERSION 3.14)
project(mips_pipeline_engine CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(ENGINE_SOURCES
  src/Instruction.cpp src/RegisterFile.cpp src/Memory.cpp src/HazardDetection.cpp
  src/ForwardingUnit.cpp src/Scheduler.cpp src/PipelineCPU.cpp src/Engine.cpp)

add_library(mips_core STATIC ${ENGINE_SOURCES})
target_include_directories(mips_core PUBLIC include)

add_executable(mips_engine src/main.cpp)
target_link_libraries(mips_engine mips_core)

file(GLOB TEST_SOURCES ${CMAKE_SOURCE_DIR}/../tests/*.cpp)
add_executable(mips_tests ${TEST_SOURCES})
target_link_libraries(mips_tests mips_core)
enable_testing()
add_test(NAME engine_tests COMMAND mips_tests)
