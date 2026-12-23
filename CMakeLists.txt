cmake_minimum_required(VERSION 3.30)
project(ClonkPlanet)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# OFF: only the servers (clonk_server, masterserver), they need zlib and nothing else
option(CLONK_BUILD_GAME "Build the game and the launcher" ON)
if(CLONK_BUILD_GAME)
    find_package(OpenGL REQUIRED)
    find_package(GLEW REQUIRED)
    find_package(glfw3 REQUIRED)
    find_package(Freetype REQUIRED)
endif()
find_package(ZLIB REQUIRED)
find_package(Threads REQUIRED)

if(UNIX)
    add_definitions(-DLINUX)
endif()
add_definitions(-DC4ENGINE)

# The build directory is playable and laid out like the installed game: the programs at the top, the
# game's files in planet_data/ and the launcher's in launcher_data/. Libraries and tests have their
# own folders.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
add_compile_definitions(PLANET_DATA_DIR="planet_data" LAUNCHER_DATA_DIR="launcher_data")

if(MSVC)
    add_compile_options(/W4 /wd4996 /wd4100 /wd4244 /wd4305 /wd4505 /wd4189)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -Wno-unused-parameter -Wno-sign-compare -Wno-unused-but-set-variable -Wno-cast-function-type -Wno-parentheses -Wno-format-overflow -Wno-dangling-else -Wno-maybe-uninitialized)
    # The compiler tables use offsetof on classes that are not standard-layout; GCC and Clang support
    # that for classes without virtual bases
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Wno-invalid-offsetof>)
    # Network games: all computers have to calculate the same (no fused multiply-add)
    add_compile_options(-ffp-contract=off)
    # set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fsanitize=address,undefined -g")
    # set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -fsanitize=address,undefined")
endif()

include_directories(
    ${CMAKE_SOURCE_DIR}/engine/inc
    ${CMAKE_SOURCE_DIR}/standard/inc
    ${CMAKE_SOURCE_DIR}/standard/inc/external
    ${CMAKE_SOURCE_DIR}/standard/unibase
    ${FREETYPE_INCLUDE_DIRS}
)

file(GLOB_RECURSE SRC_FILES
    "engine/src/*.cpp"
    "standard/src/*.cpp"
    "standard/unibase/*.c"
    "standard/unibase/*.cpp"
)

if(WIN32 AND NOT MINGW)
    message(FATAL_ERROR "Windows builds use MinGW-w64 (MSYS2 UCRT64): the engine relies on its POSIX functions")
endif()

# copy resources to the build directory

add_custom_target(planet_data_sync ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/planet_data" "${CMAKE_BINARY_DIR}/planet_data"
    COMMENT "Syncing game resources"
)

set(EXTRA_LIBS "")
if(UNIX)
    list(APPEND EXTRA_LIBS m)
elseif(WIN32)
    # winmm: the music plays on the system's MIDI synthesizer
    list(APPEND EXTRA_LIBS ws2_32 winmm)
endif()

# miniaudio loads the audio backends at runtime
list(APPEND EXTRA_LIBS Threads::Threads ${CMAKE_DL_LIBS})

if(CLONK_BUILD_GAME)
    add_executable(clonk ${SRC_FILES})
    target_link_libraries(clonk PRIVATE OpenGL::GL GLEW::GLEW glfw ZLIB::ZLIB ${FREETYPE_LIBRARIES} ${EXTRA_LIBS})
    add_dependencies(clonk planet_data_sync)
    if(UNIX AND NOT APPLE)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS engine/res/cp.ico)
        file(READ engine/res/cp.ico icon_bytes HEX)
        string(REGEX REPLACE "(..)" "0x\\1," icon_bytes "${icon_bytes}")
        file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/generated/EngineIcon.h"
            CONTENT "static const unsigned char EngineIcon[] = {@icon_bytes@};\n" @ONLY)
        target_include_directories(clonk PRIVATE "${CMAKE_BINARY_DIR}/generated")
    endif()
endif()

# The dedicated server: the same engine without window, sound and input (engine/server/Server.cpp)
set(SERVER_SRC_FILES ${SRC_FILES})
list(FILTER SERVER_SRC_FILES EXCLUDE REGEX "/standard/src/(StdFont|StdKey|StdJoystick|DSoundX|MidiPlayer|MiniAudio)\\.cpp$")
add_executable(clonk_server ${SERVER_SRC_FILES} engine/server/Server.cpp)
target_compile_definitions(clonk_server PRIVATE CLONK_SERVER)
target_link_libraries(clonk_server PRIVATE ZLIB::ZLIB Threads::Threads)
if(WIN32)
    target_link_libraries(clonk_server PRIVATE ws2_32 winmm)
endif()
add_dependencies(clonk_server planet_data_sync)

if(MINGW)
    # Windows 7 API level: newer headers emit inline wrappers for Windows 10 only functions
    foreach(program IN ITEMS clonk clonk_server)
        if(TARGET ${program})
            target_compile_definitions(${program} PRIVATE _WIN32_WINNT=0x0601)
        endif()
    endforeach()
endif()

set(MS_LIBS "")
if(UNIX)
    list(APPEND MS_LIBS pthread)
elseif(WIN32)
    list(APPEND MS_LIBS ws2_32)
endif()

add_executable(masterserver masterserver/masterserver.cpp)
target_link_libraries(masterserver PRIVATE ${MS_LIBS})

# The programs' icon on Windows (the launcher has its own)
if(WIN32)
    foreach(program IN ITEMS clonk clonk_server masterserver)
        if(TARGET ${program})
            target_sources(${program} PRIVATE engine/res/icon.rc)
        endif()
    endforeach()
endif()

include(CMakeDependentOption)
cmake_dependent_option(CLONK_BUILD_LAUNCHER "Build the launcher" ON CLONK_BUILD_GAME OFF)
option(CLONK_BUILD_TESTS "Build the tests (they need the launcher)" OFF)
if(CLONK_BUILD_LAUNCHER)

# Copy launcher resource folders to the build directory
add_custom_target(launcher_resources_sync ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/launcher/data" "${CMAKE_BINARY_DIR}/launcher_data"
    COMMENT "Syncing launcher resources"
)

# The launcher's toolkit (launcher/ui): widgets drawn in software, windows with GLFW
file(GLOB LAUNCHER_TOOLKIT_SRC_FILES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/launcher/ui/*.cpp)
add_library(launcher_toolkit STATIC ${LAUNCHER_TOOLKIT_SRC_FILES} standard/src/StdKey.cpp standard/src/StdJoystick.cpp)
target_include_directories(launcher_toolkit PUBLIC ${CMAKE_SOURCE_DIR}/launcher/ui PRIVATE ${FREETYPE_INCLUDE_DIRS})
target_link_libraries(launcher_toolkit PUBLIC OpenGL::GL glfw ZLIB::ZLIB ${FREETYPE_LIBRARIES} Threads::Threads)
if(WIN32)
    target_link_libraries(launcher_toolkit PUBLIC shell32)
endif()

# The launcher: the app code is a library for the tests, the program is its main.cpp. Sounds with
# miniaudio, music with the engine's MIDI player.
file(GLOB LAUNCHER_APP_SRC_FILES CONFIGURE_DEPENDS
    ${CMAKE_SOURCE_DIR}/launcher/app/*.cpp
    ${CMAKE_SOURCE_DIR}/launcher/common/*.cpp
)
list(FILTER LAUNCHER_APP_SRC_FILES EXCLUDE REGEX "/launcher/app/main\\.cpp$")
add_library(launcher_app STATIC ${LAUNCHER_APP_SRC_FILES} standard/src/StdIniRegistry.cpp standard/src/MidiPlayer.cpp
    standard/src/MiniAudio.cpp)
target_include_directories(launcher_app PUBLIC ${CMAKE_SOURCE_DIR}/launcher/app ${CMAKE_SOURCE_DIR}/launcher/common)
target_link_libraries(launcher_app PUBLIC launcher_toolkit ${CMAKE_DL_LIBS})
if(WIN32)
    target_link_libraries(launcher_app PUBLIC ws2_32 iphlpapi winmm)
endif()

add_executable(clonk_launcher WIN32 launcher/app/main.cpp)
if(WIN32)
    target_sources(clonk_launcher PRIVATE launcher/app/launcher.rc)
endif()
target_link_libraries(clonk_launcher PRIVATE launcher_app)
add_dependencies(clonk_launcher planet_data_sync launcher_resources_sync)

# Tests (cmake -DCLONK_BUILD_TESTS=ON, then ctest --test-dir build)
if(CLONK_BUILD_TESTS)
enable_testing()
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")
add_executable(test_groupedit tests/test_groupedit.cpp)
target_link_libraries(test_groupedit PRIVATE launcher_app)
add_test(NAME groupedit COMMAND test_groupedit "${CMAKE_SOURCE_DIR}/planet_data")

add_executable(test_explorer tests/test_explorer.cpp)
target_link_libraries(test_explorer PRIVATE launcher_app)
add_test(NAME explorer COMMAND test_explorer "${CMAKE_SOURCE_DIR}/planet_data" "${CMAKE_SOURCE_DIR}/launcher/data")

add_executable(test_config tests/test_config.cpp launcher/common/ConfigManager.cpp standard/src/StdIniRegistry.cpp)
add_test(NAME config COMMAND test_config)

# the test has its own GLFW functions
add_executable(test_joystick tests/test_joystick.cpp standard/src/StdJoystick.cpp)
target_include_directories(test_joystick PRIVATE $<TARGET_PROPERTY:glfw,INTERFACE_INCLUDE_DIRECTORIES>)
add_test(NAME joystick COMMAND test_joystick)

add_executable(test_menu tests/test_menu.cpp)
target_link_libraries(test_menu PRIVATE launcher_toolkit)
add_test(NAME menu COMMAND test_menu "${CMAKE_SOURCE_DIR}/launcher/data/fonts/tahoma.ttf")

# the toolkit's controls (POSIX processes in the test)
if(UNIX)
    add_executable(test_controls tests/test_controls.cpp)
    target_link_libraries(test_controls PRIVATE launcher_toolkit)
    add_test(NAME controls COMMAND test_controls "${CMAKE_SOURCE_DIR}/launcher/data/fonts/tahoma.ttf")
endif()

# the network watch against a local fake host (POSIX sockets in the test)
if(UNIX)
    add_executable(test_network tests/test_network.cpp)
    target_link_libraries(test_network PRIVATE launcher_app)
    add_test(NAME network COMMAND test_network "${CMAKE_SOURCE_DIR}/launcher/data")
endif()

# the options dialog with a scratch configuration (Comic Sans of planet_data for the skin)
if(UNIX)
    add_executable(test_options tests/test_options.cpp)
    target_link_libraries(test_options PRIVATE launcher_app)
    add_test(NAME options COMMAND test_options "${CMAKE_SOURCE_DIR}/launcher/data" "${CMAKE_SOURCE_DIR}/planet_data")
endif()

# the main window's actions on copies of the game's files
if(UNIX)
    add_executable(test_actions tests/test_actions.cpp)
    target_link_libraries(test_actions PRIVATE launcher_app)
    add_test(NAME actions COMMAND test_actions "${CMAKE_SOURCE_DIR}/launcher/data" "${CMAKE_SOURCE_DIR}/planet_data")
endif()

# the scenario dialogs, help, quick start (with a stand-in for the engine), splash
if(UNIX)
    add_executable(test_dialogs tests/test_dialogs.cpp)
    target_link_libraries(test_dialogs PRIVATE launcher_app)
    add_test(NAME dialogs COMMAND test_dialogs "${CMAKE_SOURCE_DIR}/launcher/data" "${CMAKE_SOURCE_DIR}/planet_data")
endif()

endif() # CLONK_BUILD_TESTS

endif() # CLONK_BUILD_LAUNCHER

# ------------------------------------------------------------------------------------------------
# Installation: a portable game folder (cmake --install build --prefix <dir>), used for releases.
# The same layout as in the build directory; the launcher and the engine write players,
# savegames and scenarios into planet_data/.

set(CLONK_PROGRAMS clonk_server masterserver)
if(CLONK_BUILD_GAME)
    list(APPEND CLONK_PROGRAMS clonk)
endif()
if(CLONK_BUILD_LAUNCHER)
    list(APPEND CLONK_PROGRAMS clonk_launcher)
endif()

if(UNIX AND NOT APPLE)
    # bundled libraries in lib/; DT_RPATH (not RUNPATH) so that it also applies to their dependencies
    set_target_properties(${CLONK_PROGRAMS} PROPERTIES INSTALL_RPATH "$ORIGIN/lib")
    foreach(program IN LISTS CLONK_PROGRAMS)
        target_link_options(${program} PRIVATE "LINKER:--disable-new-dtags")
    endforeach()
endif()

install(TARGETS ${CLONK_PROGRAMS} RUNTIME DESTINATION .)
install(DIRECTORY planet_data/ DESTINATION planet_data)
install(FILES LICENSE.txt README.md DESTINATION .)
install(FILES engine/license.txt DESTINATION . RENAME License-Engine.txt)
if(CLONK_BUILD_LAUNCHER)
    install(DIRECTORY launcher/data/ DESTINATION launcher_data)
endif()

# Make the folder self-contained: the libraries that are not part of the system
if(WIN32 OR (UNIX AND NOT APPLE))
    if(WIN32)
        set(CLONK_DEPLOY_WINDOWS TRUE)
        # the MinGW / MSYS2 directories with the DLLs (in order of preference)
        get_filename_component(compiler_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
        set(dll_dirs "${compiler_dir}")
        foreach(root IN LISTS CMAKE_FIND_ROOT_PATH)
            list(APPEND dll_dirs "${root}/bin")
        endforeach()
        set(CLONK_DLL_DIRS "${dll_dirs}" CACHE STRING "Directories with the DLLs to ship, in order of preference")
        set(CLONK_DEPLOY_SEARCH_DIRS "${CLONK_DLL_DIRS}")
        set(CLONK_DEPLOY_SYSTEM_REGEXES ".*[/\\\\][Ww][Ii][Nn][Dd][Oo][Ww][Ss][/\\\\].*")
    else()
        set(CLONK_DEPLOY_WINDOWS FALSE)
        set(CLONK_DEPLOY_SEARCH_DIRS "")
        # Core libraries of every Linux desktop are left to the system
        set(system_libs
            ld-linux libc[.]so libm[.]so libmvec libdl[.]so libpthread[.]so librt[.]so libresolv[.]so
            libutil[.]so libgcc_s[.]so libstdc[+][+][.]so libatomic[.]so
            libGL[.]so libGLX libEGL libGLdispatch libOpenGL libGLU libdrm libgbm libvulkan
            libX11 libxcb libXau libXdmcp libXext libXrender libXi[.]so libXrandr libXcursor libXinerama
            libXfixes libXxf86vm libxkbcommon libwayland libSM[.]so libICE[.]so
            libasound libpulse libpipewire libjack
            libfontconfig libfreetype libexpat libz[.]so libbz2 liblzma libzstd libbrotli libpng libharfbuzz
            libgraphite2 libglib-2 libgobject-2 libgio-2 libgmodule-2 libgthread-2 libpcre2-8 libffi
            libdbus-1 libsystemd libudev libcap[.]so libselinux libmount libblkid libuuid libgssapi libkrb5
            libk5crypto libcom_err libssl libcrypto libgcrypt libgpg-error liblz4)
        list(TRANSFORM system_libs PREPEND ".*/")
        set(CLONK_DEPLOY_SYSTEM_REGEXES "${system_libs}")
    endif()
    configure_file(cmake/DeployRuntime.cmake.in DeployRuntime.cmake @ONLY)
    install(SCRIPT "${CMAKE_BINARY_DIR}/DeployRuntime.cmake")
endif()
