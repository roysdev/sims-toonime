cmake_minimum_required(VERSION 3.24)
project(Daybloom VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
  add_compile_options(/utf-8 /MP /permissive-)
endif()

include(CTest)
add_library(household src/game.cpp src/layout.cpp src/sim/objects.cpp src/sim/building.cpp src/sim/navigation.cpp
    src/sim/autonomy.cpp src/sim/actions.cpp src/sim/dinner.cpp src/sim/clock.cpp src/sim/save.cpp
    src/sim/neighborhood.cpp)
target_include_directories(household PUBLIC src)
if(BUILD_TESTING)
  add_executable(household_tests tests/game_tests.cpp tests/sim/scenarios.cpp)
  target_compile_definitions(household_tests PRIVATE SAVE_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/saves")
  target_link_libraries(household_tests PRIVATE household)
  add_test(NAME household COMMAND household_tests)
endif()
option(DAYBLOOM_GAME "Build the interactive Vulkan game" ON)
if(NOT DAYBLOOM_GAME)
  return()
endif()

include(FetchContent)
find_package(Vulkan REQUIRED COMPONENTS glslc)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
set(USE_MSVC_RUNTIME_LIBRARY_DLL OFF CACHE BOOL "" FORCE)

FetchContent_Declare(glfw GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 7b6aead9fb88b3623e3b3725ebb42670cbe4c579)
FetchContent_Declare(glm GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 0af55ccecd98d4e5a8d1fad7de25ba429d60e863 SOURCE_SUBDIR headers_only)
FetchContent_Declare(stb GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG 31c1ad37456438565541f4919958214b6e762fb4 SOURCE_SUBDIR headers_only)
FetchContent_Declare(tinygltf_src GIT_REPOSITORY https://github.com/syoyo/tinygltf.git
    GIT_TAG 14ba27113ebd507ebeb7cba8ecaeab8df3921b27 SOURCE_SUBDIR headers_only)
FetchContent_MakeAvailable(glfw glm stb tinygltf_src)

foreach(stage IN ITEMS toon.vert resident.vert toon.frag ui.frag post.vert post.frag shadow.frag)
  set(input "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${stage}")
  set(output "${CMAKE_CURRENT_BINARY_DIR}/shaders/${stage}.spv")
  add_custom_command(OUTPUT "${output}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/shaders"
    COMMAND Vulkan::glslc "${input}" -o "${output}"
    DEPENDS "${input}" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/frame.glsl"
            "${CMAKE_CURRENT_SOURCE_DIR}/shaders/resident.glsl" VERBATIM)
  list(APPEND shaders "${output}")
endforeach()

add_library(art STATIC src/scene.cpp src/bitmap.cpp)
target_include_directories(art SYSTEM PUBLIC "${glm_SOURCE_DIR}" "${stb_SOURCE_DIR}" "${tinygltf_src_SOURCE_DIR}")
target_compile_definitions(art PUBLIC NOMINMAX GLFW_INCLUDE_NONE GLM_FORCE_DEPTH_ZERO_TO_ONE)
target_link_libraries(art PUBLIC household)
if(BUILD_TESTING)
  add_executable(scale_tests tests/scale_tests.cpp)
  target_link_libraries(scale_tests PRIVATE art)
  add_test(NAME scale COMMAND scale_tests)
endif()

add_executable(Daybloom src/main.cpp src/app.cpp src/map.cpp src/creator.cpp src/catalog.cpp
    src/live.cpp src/ui.cpp src/renderer.cpp src/resident.cpp src/portraits.cpp src/materials.cpp
    tests/playthrough.cpp ${shaders})
target_link_libraries(Daybloom PRIVATE art glfw Vulkan::Vulkan)
if(WIN32)
  target_link_libraries(Daybloom PRIVATE winmm)
  set_target_properties(Daybloom PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
set_target_properties(Daybloom PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin/$<CONFIG>")
target_compile_definitions(Daybloom PRIVATE
  DAYBLOOM_ASSETS="${CMAKE_CURRENT_SOURCE_DIR}/large_assets"
  DAYBLOOM_SHADERS="${CMAKE_CURRENT_BINARY_DIR}/shaders")
install(TARGETS Daybloom RUNTIME DESTINATION .)
install(FILES ${shaders} DESTINATION shaders)
install(DIRECTORY large_assets DESTINATION .
    PATTERN "*.dat" EXCLUDE PATTERN "screenshots" EXCLUDE PATTERN "authoring" EXCLUDE
    PATTERN "blossom.glb" EXCLUDE PATTERN "sprout.glb" EXCLUDE
    PATTERN "home-materials.png" EXCLUDE)
install(FILES "${glfw_SOURCE_DIR}/LICENSE.md" DESTINATION licenses RENAME glfw.md)
install(FILES "${glm_SOURCE_DIR}/copying.txt" DESTINATION licenses RENAME glm.txt)
install(FILES "${stb_SOURCE_DIR}/LICENSE" DESTINATION licenses RENAME stb.txt)
install(FILES "${tinygltf_src_SOURCE_DIR}/LICENSE" DESTINATION licenses RENAME tinygltf.txt)
file(READ "${tinygltf_src_SOURCE_DIR}/json.hpp" JSON_HEADER LIMIT 2000)
string(FIND "${JSON_HEADER}" "*/" LICENSE_END)
string(SUBSTRING "${JSON_HEADER}" 0 ${LICENSE_END} JSON_LICENSE)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/nlohmann-json.txt" "${JSON_LICENSE}*/\n")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/nlohmann-json.txt" DESTINATION licenses)
install(FILES README.md DESTINATION .)
install(DIRECTORY docs DESTINATION .)

