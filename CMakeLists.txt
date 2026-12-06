cmake_minimum_required(VERSION 3.25)
project(DeskBoard LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
add_compile_options(/utf-8 /W4 /permissive-)

file(GLOB CORE_SOURCES CONFIGURE_DEPENDS
  src/model/*.cpp
  src/platform/*.cpp
  src/ui/NoteLayout.cpp
  src/ui/CalendarLayout.cpp)
add_library(deskboard_core STATIC ${CORE_SOURCES})
target_include_directories(deskboard_core PUBLIC src)
target_link_libraries(deskboard_core PUBLIC user32 gdi32 d2d1 dwrite dwmapi shcore imm32 shell32 advapi32 ole32
                      windowscodecs)

file(GLOB TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
add_executable(deskboard_tests ${TEST_SOURCES})
target_link_libraries(deskboard_tests PRIVATE deskboard_core)

file(GLOB APP_SOURCES CONFIGURE_DEPENDS src/app/*.cpp src/ui/*.cpp)
list(REMOVE_ITEM APP_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/NoteLayout.cpp
     ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/CalendarLayout.cpp)
if(APP_SOURCES)
  add_executable(DeskBoard WIN32 ${APP_SOURCES} res/app.manifest res/app.rc)
  # winhttp.dll solo se carga al descargar una fuente del catálogo (no en el arranque ni en reposo).
  target_link_libraries(DeskBoard PRIVATE deskboard_core winhttp delayimp comdlg32)
  target_link_options(DeskBoard PRIVATE /DELAYLOAD:winhttp.dll)
endif()
