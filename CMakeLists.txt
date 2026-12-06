cmake_minimum_required(VERSION 3.20)
project(f2b_remaster VERSION 0.5.0 LANGUAGES C CXX)

option(F2B_MACOS_BUNDLE "Build a native macOS .app bundle on Apple platforms" ON)
option(F2B_MACOS_UNIVERSAL "Build Universal macOS binary (arm64 + x86_64)" OFF)

if(APPLE AND F2B_MACOS_UNIVERSAL AND NOT CMAKE_OSX_ARCHITECTURES)
	set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS Universal architectures" FORCE)
endif()
if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
	set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(F2B_SOURCES
	cabinet.cpp
	camera.cpp
	collision.cpp
	cutscene.cpp
	cutscenecin.cpp
	cutscenedps.cpp
	decoder.cpp
	file.cpp
	font.cpp
	game.cpp
	gl_funcs.cpp
	icons.cpp
	input.cpp
	installer.cpp
	inventory.cpp
	main.cpp
	mdec.cpp
	menu.cpp
	mixer.cpp
	mod_loader.cpp
	opcodes.cpp
	overlay_ui.cpp
	raycast.cpp
	render.cpp
	resource.cpp
	saveload.cpp
	scaler.cpp
	screenshot.cpp
	sound.cpp
	spritecache.cpp
	stub.cpp
	texturecache.cpp
	trigo.cpp
	util.cpp
	xmiplayer.cpp
	third_party/imgui/imgui.cpp
	third_party/imgui/imgui_draw.cpp
	third_party/imgui/imgui_tables.cpp
	third_party/imgui/imgui_widgets.cpp
	third_party/imgui/backends/imgui_impl_sdl2.cpp
	third_party/imgui/backends/imgui_impl_opengl3.cpp
	third_party/stb_vorbis.c
)

if(APPLE AND F2B_MACOS_BUNDLE)
	add_executable(f2b-remaster MACOSX_BUNDLE ${F2B_SOURCES})
	set_target_properties(f2b-remaster PROPERTIES
		OUTPUT_NAME "Fade To Black Remaster"
		MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/macos/Info.plist.in"
	)
else()
	add_executable(f2b-remaster ${F2B_SOURCES})
endif()
target_include_directories(f2b-remaster PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}
	${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui
	${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui/backends
)

if(EMSCRIPTEN)
	set_target_properties(f2b-remaster PROPERTIES SUFFIX ".js")

	target_compile_definitions(f2b-remaster PRIVATE IMGUI_IMPL_OPENGL_ES3)

	target_compile_options(f2b-remaster PRIVATE
		-O2
		-Wall
		-Wno-sign-compare
		-Wno-unused-function
		-sUSE_SDL=2
		-sUSE_ZLIB=1
	)

	target_link_options(f2b-remaster PRIVATE
		-O2
		-sUSE_SDL=2
		-sUSE_ZLIB=1
		-sMIN_WEBGL_VERSION=2
		-sMAX_WEBGL_VERSION=2
		-sFULL_ES3=1
		-sALLOW_MEMORY_GROWTH=1
		-sINITIAL_MEMORY=67108864
		-sFORCE_FILESYSTEM=1
		-lidbfs.js
		"-sEXPORTED_FUNCTIONS=['_main','_f2b_start_browser','_f2b_notify_resize','_f2b_toggle_fog','_f2b_toggle_lighting','_f2b_toggle_modern_controls','_f2b_is_modern_controls','_f2b_toggle_options']"
		"-sEXPORTED_RUNTIME_METHODS=['ccall','cwrap','FS','IDBFS']"
	)

	# Copy browser launcher shell alongside the compiled .js/.wasm
	add_custom_command(TARGET f2b-remaster POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			${CMAKE_CURRENT_SOURCE_DIR}/web/index.html
			$<TARGET_FILE_DIR:f2b-remaster>/index.html
		COMMENT "Copying WebAssembly browser shell (web/index.html)"
	)
else()
	include(FetchContent)

	# SDL2
	find_package(SDL2 QUIET)
	if(NOT SDL2_FOUND)
		message(STATUS "SDL2 not found on system; fetching SDL2 via FetchContent...")
		set(SDL_SHARED OFF CACHE BOOL "" FORCE)
		set(SDL_STATIC ON CACHE BOOL "" FORCE)
		set(SDL_TEST OFF CACHE BOOL "" FORCE)
		FetchContent_Declare(
			SDL2
			GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
			GIT_TAG release-2.30.9
			GIT_SHALLOW TRUE
		)
		FetchContent_MakeAvailable(SDL2)
	endif()

	# ZLIB
	find_package(ZLIB QUIET)
	if(NOT ZLIB_FOUND)
		message(STATUS "ZLIB not found on system; fetching zlib via FetchContent...")
		set(ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
		FetchContent_Declare(
			zlib
			GIT_REPOSITORY https://github.com/madler/zlib.git
			GIT_TAG v1.3.1
			GIT_SHALLOW TRUE
		)
		FetchContent_MakeAvailable(zlib)
		if(TARGET zlibstatic)
			add_library(ZLIB::ZLIB ALIAS zlibstatic)
			target_include_directories(zlibstatic PUBLIC
				${zlib_SOURCE_DIR}
				${zlib_BINARY_DIR}
			)
		endif()
	endif()

	find_package(OpenGL REQUIRED)

	if(TARGET SDL2::SDL2main)
		target_link_libraries(f2b-remaster PRIVATE SDL2::SDL2main)
	endif()
	if(TARGET SDL2::SDL2-static)
		target_link_libraries(f2b-remaster PRIVATE SDL2::SDL2-static)
	elseif(TARGET SDL2::SDL2)
		target_link_libraries(f2b-remaster PRIVATE SDL2::SDL2)
	endif()

	target_link_libraries(f2b-remaster PRIVATE ZLIB::ZLIB OpenGL::GL)

	if(MSVC)
		target_compile_options(f2b-remaster PRIVATE /W3 /D_CRT_SECURE_NO_WARNINGS)
	else()
		target_compile_options(f2b-remaster PRIVATE -Wall -Wno-sign-compare -Wno-unused-function)
		if(MINGW)
			target_link_options(f2b-remaster PRIVATE -static)
		elseif(APPLE)
			target_compile_definitions(f2b-remaster PRIVATE GL_SILENCE_DEPRECATION)
		endif()
	endif()

	if(APPLE AND F2B_MACOS_BUNDLE)
		# Stage controls.cfg and bundled General MIDI SoundFont inside .app/Contents/Resources/
		add_custom_command(TARGET f2b-remaster POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E make_directory
				"$<TARGET_BUNDLE_CONTENT_DIR:f2b-remaster>/Resources"
			COMMAND ${CMAKE_COMMAND} -E copy_if_different
				"${CMAKE_CURRENT_SOURCE_DIR}/controls.cfg"
				"$<TARGET_BUNDLE_CONTENT_DIR:f2b-remaster>/Resources/controls.cfg"
			COMMENT "Staging macOS bundle resources"
		)
		if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/soundfont.sf2")
			add_custom_command(TARGET f2b-remaster POST_BUILD
				COMMAND ${CMAKE_COMMAND} -E copy_if_different
					"${CMAKE_CURRENT_SOURCE_DIR}/assets/soundfont.sf2"
					"$<TARGET_BUNDLE_CONTENT_DIR:f2b-remaster>/Resources/soundfont.sf2"
			)
		endif()
	else()
		# Copy controls.cfg alongside executable
		add_custom_command(TARGET f2b-remaster POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E copy_if_different
				${CMAKE_CURRENT_SOURCE_DIR}/controls.cfg
				$<TARGET_FILE_DIR:f2b-remaster>/controls.cfg
		)
	endif()
endif()
