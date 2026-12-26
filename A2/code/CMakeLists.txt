
cmake_minimum_required (VERSION 3.16)

project(FluidSimulationSystem VERSION 1.0
		DESCRIPTION "A simple system for fluid simulation"
		LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
if(MSVC)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/openmp>)
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# where to find the .h
include_directories(
	"./third_party/imgui/include"
	"./third_party/glfw/include"
	"./third_party/glad/include"
	"./third_party/boost_1_84_0"
	"./third_party/glm"
	"./third_party/stb"
	"./common/include"
	"./fluid2d/"
	"./fluid2d/Lagrangian/include"
	"./fluid2d/Eulerian/include"
	"./fluid3d/"
	"./fluid3d/Lagrangian/include"
	"./fluid3d/Eulerian/include"
	"./ui/include"
	"."
)

# third party
add_subdirectory("./third_party/imgui")
add_subdirectory("./third_party/glad")
# GLM is header-only.

# common
add_subdirectory("./common")

# 2d simulation scheme
add_subdirectory("./fluid2d/Lagrangian")
add_subdirectory("./fluid2d/Eulerian")

# 3d simulation scheme
add_subdirectory("./fluid3d/Lagrangian")
add_subdirectory("./fluid3d/Eulerian")

# ui
add_subdirectory("./ui")

# exe
add_executable (FluidSimulationSystem "code.cpp" "code.h" "a2/Experiments.cpp")

# just need ui's lib to run
target_link_libraries(FluidSimulationSystem PRIVATE ui)
# target_include_directories(${PROJECT_NAME} PRIVATE "./ui/include")



enable_testing()
add_test(NAME ParticlePhysics COMMAND FluidSimulationSystem --test)
# Include direct dependencies for localized MSVC/Ninja configurations.
file(GLOB pbf_headers CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/a2/*.h")
set_source_files_properties(code.cpp a2/Experiments.cpp PROPERTIES OBJECT_DEPENDS "${pbf_headers}")
