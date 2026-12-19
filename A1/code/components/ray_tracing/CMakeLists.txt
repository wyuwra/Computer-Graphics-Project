cmake_minimum_required(VERSION 3.18)

# Share the existing geometry and material implementations with experiment 2.
set(RAYCAST_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../ray_cast")
add_library(RayTracingCore STATIC
    src/RayTracingRenderer.cpp
    src/AreaLightSampler.cpp
    src/KDTree.cpp
    "${RAYCAST_DIR}/src/VertexTransformer.cpp"
    "${RAYCAST_DIR}/src/intersections/intersections.cpp"
    "${RAYCAST_DIR}/src/shaders/Lambertian.cpp"
    "${RAYCAST_DIR}/src/shaders/Phong.cpp"
    "${RAYCAST_DIR}/src/shaders/CookTorrance.cpp"
)
target_include_directories(RayTracingCore PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${RAYCAST_DIR}/include"
)

add_library(RayTracing SHARED src/Adapter.cpp)
target_link_libraries(RayTracing PRIVATE RayTracingCore NRServer)

# Exercise the production parser, CPU renderer, DLL registration and screen handoff.
add_executable(RayTracingBaselineTests
    tests/BaselineTests.cpp
    "${RAYCAST_DIR}/src/RayCastRenderer.cpp"
    "${APP_DIR}/src/importer/ScnImporter.cpp"
    "${APP_DIR}/src/asset/SceneBuilder.cpp"
)
target_include_directories(RayTracingBaselineTests PRIVATE "${APP_DIR}/include")
target_link_libraries(RayTracingBaselineTests PRIVATE RayTracingCore NRServer)
# The test executable loads the same NRServer.dll as the application.
set_target_properties(RayTracingBaselineTests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
add_dependencies(RayTracingBaselineTests RayTracing)
add_test(NAME RayTracingBaseline COMMAND RayTracingBaselineTests
    ray_tracing/step1_baseline.scn "$<TARGET_FILE:RayTracing>")
set_tests_properties(RayTracingBaseline PROPERTIES
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/../resource")

add_executable(RayTracingReflectionTests
    tests/ReflectionTests.cpp
    "${APP_DIR}/src/importer/ScnImporter.cpp"
    "${APP_DIR}/src/asset/SceneBuilder.cpp"
)
target_include_directories(RayTracingReflectionTests PRIVATE "${APP_DIR}/include")
target_link_libraries(RayTracingReflectionTests PRIVATE RayTracingCore NRServer)
set_target_properties(RayTracingReflectionTests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
add_dependencies(RayTracingReflectionTests RayTracing)
add_test(NAME RayTracingReflection COMMAND RayTracingReflectionTests
    ray_tracing/step2_reflection.scn "$<TARGET_FILE:RayTracing>")
set_tests_properties(RayTracingReflection PROPERTIES
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/../resource" TIMEOUT 30)

add_executable(RayTracingRefractionTests
    tests/RefractionTests.cpp
    "${APP_DIR}/src/importer/ScnImporter.cpp"
    "${APP_DIR}/src/asset/SceneBuilder.cpp"
)
target_include_directories(RayTracingRefractionTests PRIVATE "${APP_DIR}/include")
target_link_libraries(RayTracingRefractionTests PRIVATE RayTracingCore NRServer)
set_target_properties(RayTracingRefractionTests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
add_dependencies(RayTracingRefractionTests RayTracing)
add_test(NAME RayTracingRefraction COMMAND RayTracingRefractionTests
    ray_tracing/step3_refraction.scn "$<TARGET_FILE:RayTracing>")
set_tests_properties(RayTracingRefraction PROPERTIES
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/../resource" TIMEOUT 60)

add_executable(RayTracingKDTreeTests
    tests/KDTreeTests.cpp
    "${APP_DIR}/src/importer/ScnImporter.cpp"
    "${APP_DIR}/src/asset/SceneBuilder.cpp"
)
target_include_directories(RayTracingKDTreeTests PRIVATE "${APP_DIR}/include")
target_link_libraries(RayTracingKDTreeTests PRIVATE RayTracingCore NRServer)
set_target_properties(RayTracingKDTreeTests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
add_dependencies(RayTracingKDTreeTests RayTracing)
add_test(NAME RayTracingKDTree COMMAND RayTracingKDTreeTests ray_tracing "$<TARGET_FILE:RayTracing>")
set_tests_properties(RayTracingKDTree PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/../resource" TIMEOUT 60)

add_executable(RayTracingExperiment tools/Experiment.cpp
    "${APP_DIR}/src/importer/ScnImporter.cpp"
    "${APP_DIR}/src/asset/SceneBuilder.cpp")
target_include_directories(RayTracingExperiment PRIVATE "${APP_DIR}/include")
target_link_libraries(RayTracingExperiment PRIVATE RayTracingCore NRServer)
set_target_properties(RayTracingExperiment PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

add_executable(RayTracingAreaLightTests tests/AreaLightTests.cpp
    "${APP_DIR}/src/importer/ScnImporter.cpp"
    "${APP_DIR}/src/asset/SceneBuilder.cpp")
target_include_directories(RayTracingAreaLightTests PRIVATE "${APP_DIR}/include")
target_link_libraries(RayTracingAreaLightTests PRIVATE RayTracingCore NRServer)
set_target_properties(RayTracingAreaLightTests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
add_test(NAME RayTracingAreaLight COMMAND RayTracingAreaLightTests)
set_tests_properties(RayTracingAreaLight PROPERTIES
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/../resource" TIMEOUT 300)

# A1 still-life demonstration using the course geometry, light sampling and KD-tree.
add_library(StudyRenderer STATIC tools/CeladonScene.cpp tools/CeladonPathTracing.cpp)
target_include_directories(StudyRenderer PUBLIC tools)
target_compile_features(StudyRenderer PUBLIC cxx_std_20)
target_link_libraries(StudyRenderer PUBLIC RayTracingCore)
add_executable(CeladonStudy tools/StudyMain.cpp)
target_link_libraries(CeladonStudy PRIVATE StudyRenderer)
target_sources(RayTracing PRIVATE src/StudyAdapter.cpp)
target_link_libraries(RayTracing PRIVATE StudyRenderer)
add_dependencies(NRenderer RayTracing)
foreach(name lago_disola autumn_crossing noordhoek_sunset winter_lake_01 bands)
    configure_file("${PROJECT_SOURCE_DIR}/../resource/ray_tracing/hdr/${name}.hdr"
                   "${CMAKE_BINARY_DIR}/hdr/${name}.hdr" COPYONLY)
endforeach()
set_target_properties(CeladonStudy PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")


add_test(NAME RayTracingCeladonSampling
    COMMAND "${CMAKE_COMMAND}" "-DSTUDY=$<TARGET_FILE:CeladonStudy>"
        "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/sampling-test"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/CeladonSampling.cmake")
set_tests_properties(RayTracingCeladonSampling PROPERTIES TIMEOUT 120)

add_test(NAME RayTracingOrb
    COMMAND "${CMAKE_COMMAND}" "-DSTUDY=$<TARGET_FILE:CeladonStudy>"
        "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/orb-test"
        "-DHDR=${PROJECT_SOURCE_DIR}/../resource/ray_tracing/hdr/lago_disola.hdr"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/Orb.cmake")
set_tests_properties(RayTracingOrb PROPERTIES TIMEOUT 120)

add_executable(StudyPluginTests tests/StudyPluginTests.cpp)
target_link_libraries(StudyPluginTests PRIVATE StudyRenderer NRServer)
set_target_properties(StudyPluginTests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
add_dependencies(StudyPluginTests RayTracing)
add_test(NAME RayTracingStudyPlugin COMMAND StudyPluginTests "$<TARGET_FILE:RayTracing>")
set_tests_properties(RayTracingStudyPlugin PROPERTIES WORKING_DIRECTORY "${CMAKE_BINARY_DIR}" TIMEOUT 120)
