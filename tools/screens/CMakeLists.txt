cmake_minimum_required(VERSION 3.16)
project(papyrix-screens LANGUAGES C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
get_filename_component(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

# Use the firmware package when it is installed, otherwise fetch its release.
file(GLOB QR_SOURCES "${ROOT}/.pio/libdeps/*/QRCode/src/qrcode.c")
list(SORT QR_SOURCES)
if(QR_SOURCES)
  list(GET QR_SOURCES 0 QR_SOURCE)
  get_filename_component(QR_DIR "${QR_SOURCE}" DIRECTORY)
else()
  include(FetchContent)
  FetchContent_Declare(qrcode
    URL https://codeload.github.com/ricmoo/QRCode/tar.gz/refs/tags/v0.0.1
    URL_HASH SHA256=0b40d3d3be37264f3e108f3619ad3b20c77dd6a253419d629e2d5f8477da5e07)
  FetchContent_GetProperties(qrcode)
  if(NOT qrcode_POPULATED)
    FetchContent_Populate(qrcode)
  endif()
  set(QR_DIR "${qrcode_SOURCE_DIR}/src")
  set(QR_SOURCE "${QR_DIR}/qrcode.c")
endif()

file(GLOB VIEW_SOURCES CONFIGURE_DEPENDS "${ROOT}/src/ui/views/*.cpp")
file(GLOB LIB_SRC_DIRS LIST_DIRECTORIES true "${ROOT}/lib/*/src")
file(GLOB LIB_INCLUDE_DIRS LIST_DIRECTORIES true "${ROOT}/lib/*/include")
add_executable(papyrix-screens
  main.cpp Host.cpp ReaderScenes.cpp SettingsScenes.cpp
  ${VIEW_SOURCES}
  ${ROOT}/src/ui/Elements.cpp
  ${ROOT}/src/ui/TouchLayout.cpp
  ${ROOT}/src/ui/WrappedText.cpp
  ${ROOT}/src/apps/AppRegistry.cpp
  ${ROOT}/src/apps/ClockFacePrimitives.cpp
  ${ROOT}/src/apps/LightsOut.cpp
  ${ROOT}/src/apps/Sokoban.cpp
  ${ROOT}/src/apps/SokobanLevels.cpp
  ${ROOT}/lib/GoGame/src/GoGame.cpp
  ${ROOT}/lib/RenderTypes/src/Page.cpp
  ${ROOT}/lib/RenderTypes/src/blocks/TextBlock.cpp
  ${ROOT}/lib/RenderTypes/src/blocks/ImageBlock.cpp
  ${ROOT}/lib/I18n/src/I18n.cpp
  ${ROOT}/lib/GfxRenderer/src/GfxRenderer.cpp
  ${ROOT}/lib/GfxRenderer/src/Bitmap.cpp
  ${ROOT}/lib/GfxRenderer/src/BitmapHelpers.cpp
  ${ROOT}/lib/GfxRenderer/src/HomeThumbnail.cpp
  ${ROOT}/lib/FsHelpers/src/FsHelpers.cpp
  ${ROOT}/lib/EpdFont/src/EpdFont.cpp
  ${ROOT}/lib/EpdFont/src/EpdFontFamily.cpp
  ${ROOT}/lib/EpdFont/src/StreamingEpdFont.cpp
  ${ROOT}/lib/ExternalFont/src/ExternalFont.cpp
  ${ROOT}/lib/ScriptDetector/src/ScriptDetector.cpp
  ${ROOT}/lib/Utf8/src/Utf8.cpp
  ${ROOT}/lib/ThaiShaper/src/ThaiClusterBuilder.cpp
  ${ROOT}/lib/ThaiShaper/src/ThaiCharacter.cpp
  ${ROOT}/lib/BoardSupport/src/TouchBackend.cpp
  ${ROOT}/lib/ArabicShaper/src/ArabicShaper.cpp
  ${ROOT}/lib/ArabicShaper/src/ArabicCharacter.cpp
  ${ROOT}/lib/BoardSupport/src/TouchTransform.cpp
  ${ROOT}/lib/BoardSupport/src/HardwareIdentity.cpp
  ${ROOT}/lib/BoardSupport/src/BoardProfiles.cpp
  ${ROOT}/test/mocks/platform_stubs.cpp
  ${QR_SOURCE}
)
target_compile_definitions(papyrix-screens PRIVATE TEST_BUILD PAPYRIX_TARGET_XTEINK_C3=1 PAPYRIX_VERSION="host-screens")
target_include_directories(papyrix-screens PRIVATE
  ${ROOT}/lib/GfxRenderer/src
  ${ROOT}/lib/EpdFont/src
  ${ROOT}/lib/ExternalFont/src
  ${ROOT}/lib/ThaiShaper/src
  ${ROOT}/test/mocks
  ${ROOT}/test/common
  ${ROOT}/src
  ${ROOT}/src/core
  ${ROOT}/src/content
  ${ROOT}/lib/Epub/src/Epub
  ${ROOT}/lib/Epub/src/Epub/css
  ${LIB_SRC_DIRS}
  ${LIB_INCLUDE_DIRS}
  ${QR_DIR}
)
target_compile_options(papyrix-screens PRIVATE -ffunction-sections -fdata-sections $<$<COMPILE_LANGUAGE:CXX>:-include> $<$<COMPILE_LANGUAGE:CXX>:Arduino.h>)
target_link_options(papyrix-screens PRIVATE -Wl,--gc-sections)
