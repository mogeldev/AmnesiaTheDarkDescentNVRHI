# The Vulkan backend with everything it needs in one library. HPL2Vulkan.vcxproj starts this.

cmake_minimum_required(VERSION 3.22.1)
project(HPL2Vulkan LANGUAGES C CXX)

get_filename_component(HPL2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../.." ABSOLUTE)
set(DEPENDENCIES_DIR "${HPL2_DIR}/dependencies/sources")

# The same runtime as in the Visual Studio projects of the engine
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
set(BUILD_SHARED_LIBS OFF)

set(VULKAN_HEADERS_ENABLE_MODULE OFF CACHE BOOL "" FORCE)
set(VULKAN_HEADERS_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
set(VULKAN_HEADERS_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory("${DEPENDENCIES_DIR}/vulkan-headers" vulkan-headers)

set(NVRHI_INSTALL OFF CACHE BOOL "" FORCE)
set(NVRHI_WITH_DX11 OFF CACHE BOOL "" FORCE)
set(NVRHI_WITH_DX12 OFF CACHE BOOL "" FORCE)
add_subdirectory("${DEPENDENCIES_DIR}/nvrhi" nvrhi)

set(BUILD_EXTERNAL OFF CACHE BOOL "" FORCE)
set(ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE)
set(ENABLE_HLSL OFF CACHE BOOL "" FORCE)
set(ENABLE_OPT OFF CACHE BOOL "" FORCE)
set(GLSLANG_TESTS OFF CACHE BOOL "" FORCE)
set(GLSLANG_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory("${DEPENDENCIES_DIR}/glslang" glslang)

file(GLOB BACKEND_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/*.h")
add_library(Backend STATIC ${BACKEND_FILES})
target_compile_features(Backend PRIVATE cxx_std_17)
target_compile_options(Backend PRIVATE /MP)
# MEMORY_MANAGER_ACTIVE has to be the same as in HPL2.vcxproj.
target_compile_definitions(Backend PRIVATE USE_SDL2 NOMINMAX _CRT_SECURE_NO_WARNINGS $<$<CONFIG:Debug>:MEMORY_MANAGER_ACTIVE>)
target_include_directories(Backend PRIVATE "${HPL2_DIR}/core/include" "${HPL2_DIR}/dependencies/include" "${DEPENDENCIES_DIR}/glslang")
target_link_libraries(Backend PRIVATE nvrhi nvrhi_vk Vulkan-Headers glslang SPIRV glslang-default-resource-limits)

set(MERGED_LIBRARY "${CMAKE_BINARY_DIR}/$<CONFIG>/HPL2Vulkan.lib")
add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/$<CONFIG>/HPL2Vulkan.lib"
    COMMAND "${CMAKE_AR}" /NOLOGO "/OUT:${MERGED_LIBRARY}" $<TARGET_FILE:Backend> $<TARGET_FILE:nvrhi>
            $<TARGET_FILE:nvrhi_vk> $<TARGET_FILE:glslang> $<TARGET_FILE:glslang-default-resource-limits>
    DEPENDS Backend nvrhi nvrhi_vk glslang glslang-default-resource-limits
    VERBATIM)
add_custom_target(HPL2Vulkan ALL DEPENDS "${CMAKE_BINARY_DIR}/$<CONFIG>/HPL2Vulkan.lib")
