cmake_minimum_required(VERSION 3.24)
project(GPU_TEST)
set(CMAKE_CXX_STANDARD 23)
# Toggle to set whether this is a prod build (ON) or debug (OFF)
set(PRODUCTION_BUILD OFF CACHE BOOL "Make this a production build" FORCE)

##################################
##### HOT RELOADING SETTING ######
##################################
# If we are in a production build, we are not hot reloading. If we are, we need to ensure that 
# executables and libraries both are compiled to the same folder because windows needs that setup
# If we are on linux, we need to enable position-independent code for static libraries included in 
# shared libraries. These options are run regardless because they have no effect on the other OS
if(PRODUCTION_BUILD)
       set(HOT_RELOADING OFF BOOL)
else()
       set(HOT_RELOADING ON BOOL)
       set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
       set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
       set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()

#####################################
##### STATIC LINK RUNTIME LIBS ######
#####################################

# Statically links the c and c++ runtime libraries in a prod build. This is needed for game development, if the binaries
# are to be distributed on windows, as dynamically linking the c and c++ runtime libraries is sketchy and
# very version dependent on windows.
# If developing the game, the multiple modules mean that static linking results in multiple libraries, multiple symbol definitions,
# and the project refuses to run. Thus, default shared linking is used but SIMD optimizations are nevertheless enabled

if(MSVC)
       if(NOT HOT_RELOADING)
              set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Release>:Release>")
              set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
       endif()
       add_compile_options(/arch:AVX2) # Ensures SIMD optimizations. Remove if triggers errors on apple device
else()
       if(NOT HOT_RELOADING)
              add_link_options(-static-libstdc++ -static-libgcc)
       endif()
       add_compile_options(-mavx2 -mfma) # Ensures SIMD optimizations. Remove if triggers errors on apple device
endif()


############################
##### LIBRARY OPTIONS ######
############################

# -- Set Library options --
# Forces SDL3_ttf to use the vendored versions of its libraries found in its./external folder instead of system ones
# Note that this only works if you remembered to clone the external dependencies, in this case the vendored libraries
# This may be unnecessary, especially if you have freetype installed on your system somewhere it can be easily located,
# eg if your system is linux and not windows. 
set(SDLTTF_VENDORED ON CACHE BOOL "Forces SDL3_ttf to use the vendored versions of its libraries" FORCE)
# Disables the Harfbuzz external dependency. This is by far the largest dependency, and only needed for non-latin fonts
# with unusual glyph formation (eg, arabic, where letters look different depending on where they are in the word) or
# right to left font rendering.
set(SDLTTF_PLUTOSVG OFF CACHE BOOL "Disables the plutosvg external dependency" FORCE)
set(SDLTTF_PLUTOVG OFF CACHE BOOL "Disables the plutovg external dependency" FORCE)
set(SDLTTF_HARFBUZZ OFF CACHE BOOL "Disables the Harfbuzz external dependency" FORCE)

# As with the CRTL, SDL must be linked shared in builds which are hot reloading
# There is a lot of global state in SDL, including window management, so static linking is out of the question.
if(HOT_RELOADING)
       set(SDL_SHARED ON CACHE BOOL "Ensure SDL is built as a shared lib" FORCE)
       set(SDL_STATIC OFF CACHE BOOL "Ensure SDL is built as a shared lib" FORCE)
       # Needed for SDL-ttf specifically, as that reads from the CMAKE BUILD_SHARED_LIBS variable
       set(BUILD_SHARED_LIBS ON)
endif()


######################
##### LIBRARIES ######
######################

# -- Add Libraries --
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/third_party/SDL3-3.4.12)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/third_party/SDL3_ttf-3.2.2)
# Unset here because it is not needed elsewhere
unset(BUILD_SHARED_LIBS)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb_image)


# As before, link statically in prod, link shared in non-prod
# Ideally most imgui code should be non-prod only, but this is a stopgap

if(HOT_RELOADING)
       set(IMGUI_LINK_TYPE SHARED)
else()
       set(IMGUI_LINK_TYPE STATIC)
endif()

# AS imgui has no cmake, it must be compiled and statically linked manually
set(IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui-1.92.8")
add_library(imgui_lib ${IMGUI_LINK_TYPE}
       ${IMGUI_DIR}/imgui.cpp
       ${IMGUI_DIR}/imgui_draw.cpp
       ${IMGUI_DIR}/imgui_demo.cpp
       ${IMGUI_DIR}/imgui_tables.cpp
       ${IMGUI_DIR}/imgui_widgets.cpp
       ${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp
       ${IMGUI_DIR}/backends/imgui_impl_sdlgpu3.cpp
        # Add/remove backends to match what you actually use
)
target_include_directories(imgui_lib PUBLIC
       ${IMGUI_DIR}
       ${IMGUI_DIR}/backends
)
target_link_libraries(imgui_lib PUBLIC SDL3::SDL3)
if(HOT_RELOADING)
       if(MSVC)
              target_compile_definitions(imgui_lib
                     PRIVATE "IMGUI_API=__declspec(dllexport)"
                     INTERFACE "IMGUI_API=__declspec(dllimport)"
              )
       else()
              target_compile_definitions(imgui_lib
                     PUBLIC "IMGUI_API=__attribute__((visibility(\"default\")))"
              )
       endif()
endif()


# Adds stb as a header-only library
add_library(stb_header INTERFACE)
target_include_directories(stb_header INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb/")

############################
##### SHARED SETTINGS ######
############################
# Generates a shared interface which can be used to set includes and link libraries for both the executable and the
# game layers
add_library(common_resources INTERFACE)
target_include_directories(common_resources INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/src/")
target_link_libraries(common_resources INTERFACE
       SDL3::SDL3
       SDL3_ttf::SDL3_ttf
       imgui_lib
       stb_header
       stb_image
)


########################################
##### EXECUTABLE INCLUDES AND SRC ######
########################################

# --- Your executable ---
#Bundles togetehr all cpp files in src recursively, so they can be added as an executable all as one
file(GLOB_RECURSE GAME_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")

# Gets the files needed for the host exe, and removes them from the game glob
file(GLOB_RECURSE EXE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/host/*.cpp")
list(REMOVE_ITEM GAME_SOURCES ${EXE_SOURCES})

# Links game library as a module, a library which cannot be linked at compile time
# This is necessary for hot reloading, as a SHARED library needs to be properly linked
if(HOT_RELOADING)
       add_library(game_lib MODULE ${GAME_SOURCES})
       set_target_properties(game_lib PROPERTIES PREFIX "")
else()
       add_library(game_lib STATIC ${GAME_SOURCES})
endif()

target_link_libraries(game_lib PRIVATE common_resources)

add_executable(${CMAKE_PROJECT_NAME}
    "${EXE_SOURCES}"
)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE common_resources)

if(HOT_RELOADING)
       # Links the linux library needed for hot reloading a library - windows does this by default
       target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE ${CMAKE_DL_LIBS})
       # Guarantees that game_lib is compiled before the project, but crucially does not actually link
       add_dependencies(${CMAKE_PROJECT_NAME} game_lib)
       # Creates the GAME_LIB_PATH preprocessor macro which makes it much easier to find the libraries 
       # location
       target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE GAME_LIB_PATH="$<TARGET_FILE:game_lib>")
else()
       target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE game_lib)
endif()


####################################
##### PREPROCESSOR DIRECTIVES ######
####################################

# -- Preprocessor directives creation --
if (PRODUCTION_BUILD)
       target_compile_definitions(${CMAKE_PROJECT_NAME} PUBLIC RESOURCES_PATH="./resources/")
       target_compile_definitions(${CMAKE_PROJECT_NAME} PUBLIC PRODUCTION_BUILD=1)
else()
       target_compile_definitions(${CMAKE_PROJECT_NAME} PUBLIC RESOURCES_PATH="${CMAKE_CURRENT_SOURCE_DIR}/resources/")
       target_compile_definitions(${CMAKE_PROJECT_NAME} PUBLIC PRODUCTION_BUILD=0)
       target_compile_definitions(${CMAKE_PROJECT_NAME} PUBLIC SHADER_PATH="${CMAKE_CURRENT_SOURCE_DIR}/shaders")
       set(SHADERS_OUTPUT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
endif()
# Creates the HOT_RELOAD macro for use in code
if(HOT_RELOADING)
       target_compile_definitions(common_resources INTERFACE HOT_RELOAD=1)
       if(MSVC)
              target_compile_definitions(game_lib
                     PRIVATE "GAME_API=__declspec(dllexport)"
                     INTERFACE "GAME_API=__declspec(dllimport)"
              )
              target_compile_definitions(${CMAKE_PROJECT_NAME}
                     PRIVATE "GAME_API=__declspec(dllexport)"
                     INTERFACE "GAME_API=__declspec(dllimport)"
              )
       else()
              target_compile_definitions(common_resources
                     INTERFACE "GAME_API=__attribute__((visibility(\"default\")))"
              )
       endif()
else()
       target_compile_definitions(common_resources INTERFACE HOT_RELOAD=0)
endif()

############################
##### DISABLE CONSOLE ######
############################

if(MSVC) # If using the VS compiler...
	target_compile_definitions("${CMAKE_PROJECT_NAME}" PUBLIC _CRT_SECURE_NO_WARNINGS)

	if(PRODUCTION_BUILD)
		#YOU CAN REMOVE THE CONSOLE WITH THIS LINE!
		set_target_properties("${CMAKE_PROJECT_NAME}" PROPERTIES LINK_FLAGS "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup") #no console
	endif()

elseif(MINGW) # Windows / MinGW GCC/Clang
	if(PRODUCTION_BUILD)
		# Remove console on Windows under MinGW
		target_link_options("${CMAKE_PROJECT_NAME}" PRIVATE
			-mwindows
		)
	endif()

elseif(APPLE OR UNIX) # macOS / Linux
	if(PRODUCTION_BUILD)
		target_link_options("${CMAKE_PROJECT_NAME}" PRIVATE -s)
	endif()
endif()
###############################
##### Shader compilation ######
###############################
macro(compile_shaders)
       file(GLOB_RECURSE src_shader_files
              RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}/shaders
              CONFIGURE_DEPENDS
              "${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.hlsl"
       )
       find_program(SC_EXECUTABLE shadercross REQUIRED)
       foreach(fn ${src_shader_files})
              set(in_f "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${fn}")
              set(out_f "${SHADERS_OUTPUT_DIR}/${fn}")
              string(REPLACE ".hlsl" ".spv" fn_spv ${out_f})
              string(REPLACE ".hlsl" ".msl" fn_msl ${out_f})
              string(REPLACE ".hlsl" ".dxil" fn_dxil ${out_f})
              add_custom_command(
                     OUTPUT ${fn_spv} ${fn_msl} ${fn_dxil}
                     COMMAND ${SC_EXECUTABLE} ${in_f} -o ${fn_spv}
                     COMMAND ${SC_EXECUTABLE} ${in_f} -o ${fn_msl}
                     COMMAND ${SC_EXECUTABLE} ${in_f} -o ${fn_dxil}
                     MAIN_DEPENDENCY ${in_f}
                     VERBATIM
              )
              list(APPEND out_shader_files ${fn_spv})
              list(APPEND out_shader_files ${fn_msl})
              list(APPEND out_shader_files ${fn_dxil})
       endforeach()
       add_custom_target(${PROJECT_NAME}_shaders DEPENDS ${out_shader_files})
       add_dependencies(${PROJECT_NAME} ${PROJECT_NAME}_shaders)

endmacro()

compile_shaders()

#############################
##### HOT RELOAD BUILD ######
#############################

# Added to provide targets which can be rebuilt dynamically for hot reloading
# Does not actually build anything, but means that CMAKE targetted towards
if(HOT_RELOADING)
       add_custom_target(hot_reload_all)
       add_dependencies(hot_reload_all game_lib "${PROJECT_NAME}_shaders")
       add_custom_target(hot_reload_lib)
       add_dependencies(hot_reload_lib game_lib)
       add_custom_target(hot_reload_shaders "${PROJECT_NAME}_shaders")
endif()


