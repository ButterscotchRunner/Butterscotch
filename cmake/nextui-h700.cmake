cmake_minimum_required(VERSION 3.21)

if(NOT DEFINED BINARY OR NOT DEFINED OUTPUT OR NOT DEFINED SOURCE_DIR)
    message(FATAL_ERROR "BINARY, OUTPUT, and SOURCE_DIR are required")
endif()

if(NOT EXISTS "${BINARY}")
    message(FATAL_ERROR "Butterscotch executable not found: ${BINARY}")
endif()

set(NEXTUI_URL "https://github.com/LoveRetro/NextUI/releases/download/v6.15.0/NextUI-20261013-0-all.zip")
set(WORK_DIR "${CMAKE_BINARY_DIR}/nextui-h700-package")
set(NEXTUI_ARCHIVE "${WORK_DIR}/NextUI-all.zip")
set(MINUI_ARCHIVE "${WORK_DIR}/MinUI.zip")
set(SDL_LIB_DIR "${WORK_DIR}/sdl2")
set(PACKAGE_DIR "${WORK_DIR}/Butterscotch")
set(FFMPEG_LIB_DIR "${SOURCE_DIR}/vendor/ffmpeg-h700-prefix/lib")
set(OUTPUT "${OUTPUT}")

file(REMOVE_RECURSE "${WORK_DIR}")
file(MAKE_DIRECTORY "${WORK_DIR}" "${SDL_LIB_DIR}" "${PACKAGE_DIR}")

message(STATUS "Downloading NextUI H700 runtime")
file(DOWNLOAD "${NEXTUI_URL}" "${NEXTUI_ARCHIVE}" STATUS DOWNLOAD_STATUS INACTIVITY_TIMEOUT 60 TIMEOUT 300)
list(GET DOWNLOAD_STATUS 0 DOWNLOAD_RESULT)
if(NOT DOWNLOAD_RESULT EQUAL 0)
    list(GET DOWNLOAD_STATUS 1 DOWNLOAD_ERROR)
    message(FATAL_ERROR "Failed to download NextUI: ${DOWNLOAD_ERROR}")
endif()

find_program(UNZIP_EXECUTABLE unzip)
if(NOT UNZIP_EXECUTABLE)
    message(FATAL_ERROR "unzip is required to extract the NextUI runtime")
endif()

execute_process(
    COMMAND "${UNZIP_EXECUTABLE}" -p "${NEXTUI_ARCHIVE}" MinUI.zip
    OUTPUT_FILE "${MINUI_ARCHIVE}"
    RESULT_VARIABLE UNZIP_RESULT
)
if(NOT UNZIP_RESULT EQUAL 0)
    message(FATAL_ERROR "Failed to extract MinUI.zip")
endif()

execute_process(
    COMMAND "${UNZIP_EXECUTABLE}" -j -q "${MINUI_ARCHIVE}" ".system/h700/lib/libSDL2*" -d "${SDL_LIB_DIR}"
    RESULT_VARIABLE UNZIP_RESULT
)
if(NOT UNZIP_RESULT EQUAL 0)
    message(FATAL_ERROR "Failed to extract the H700 SDL2 libraries")
endif()

set(SDL2_LIBRARY "${SDL_LIB_DIR}/libSDL2-2.0.so.0")
if(NOT EXISTS "${SDL2_LIBRARY}")
    message(FATAL_ERROR "Mali-patched libSDL2-2.0.so.0 was not found")
endif()

file(COPY "${SOURCE_DIR}/ports/nextui-h700/dist/Emus" DESTINATION "${PACKAGE_DIR}")
file(COPY "${SOURCE_DIR}/ports/nextui-h700/dist/Roms" DESTINATION "${PACKAGE_DIR}")
file(GLOB_RECURSE PACKAGE_DOT_FILES "${PACKAGE_DIR}/.DS_Store" "${PACKAGE_DIR}/*/.DS_Store")
foreach(DOT_FILE IN LISTS PACKAGE_DOT_FILES)
    file(REMOVE "${DOT_FILE}")
endforeach()

set(PAK_DIR "${PACKAGE_DIR}/Emus/h700/GMS.pak")
file(COPY "${BINARY}" DESTINATION "${PAK_DIR}")
file(MAKE_DIRECTORY "${PAK_DIR}/lib")
file(COPY "${SDL_LIB_DIR}/" DESTINATION "${PAK_DIR}/lib")
if(EXISTS "${FFMPEG_LIB_DIR}")
    foreach(FFMPEG_LIBRARY IN ITEMS
        "libavformat.so.63.1.102|libavformat.so.63"
        "libavcodec.so.63.1.102|libavcodec.so.63"
        "libavutil.so.61.1.102|libavutil.so.61"
        "libswscale.so.10.1.102|libswscale.so.10"
        "libswresample.so.7.1.102|libswresample.so.7"
    )
        string(REPLACE "|" ";" FFMPEG_PAIR "${FFMPEG_LIBRARY}")
        list(GET FFMPEG_PAIR 0 FFMPEG_VERSIONED)
        list(GET FFMPEG_PAIR 1 FFMPEG_SONAME)
        set(FFMPEG_VERSIONED_PATH "${FFMPEG_LIB_DIR}/${FFMPEG_VERSIONED}")
        if(EXISTS "${FFMPEG_VERSIONED_PATH}")
            configure_file("${FFMPEG_VERSIONED_PATH}" "${PAK_DIR}/lib/${FFMPEG_VERSIONED}" COPYONLY)
            configure_file("${FFMPEG_VERSIONED_PATH}" "${PAK_DIR}/lib/${FFMPEG_SONAME}" COPYONLY)
        else()
            message(FATAL_ERROR "Missing bundled FFmpeg library: ${FFMPEG_VERSIONED_PATH}")
        endif()
    endforeach()
endif()

if(EXISTS "${SOURCE_DIR}/vendor/gamecontrollerdb.txt")
    file(COPY "${SOURCE_DIR}/vendor/gamecontrollerdb.txt" DESTINATION "${PAK_DIR}")
endif()

file(REMOVE "${OUTPUT}")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E tar cf "${OUTPUT}" --format=zip Emus Roms
    WORKING_DIRECTORY "${PACKAGE_DIR}"
    RESULT_VARIABLE ARCHIVE_RESULT
)
if(NOT ARCHIVE_RESULT EQUAL 0)
    message(FATAL_ERROR "Failed to create the NextUI package archive")
endif()

file(REMOVE_RECURSE "${WORK_DIR}")
message(STATUS "Created ${OUTPUT}")
