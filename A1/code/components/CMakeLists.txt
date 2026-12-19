cmake_minimum_required(VERSION 3.18)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/components)

# add your component directory
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/example/CMakeLists.txt")
    add_subdirectory("./example")
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/simple_path_tracing/CMakeLists.txt")
    add_subdirectory("./simple_path_tracing")
endif()
add_subdirectory("./ray_cast")
add_subdirectory("./ray_tracing")
