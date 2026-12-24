# PC-s (Linux/Windows/macOS) fordítás: unit tesztek, ISOBUS-szimulátor, object pool ellenőrzés.
# Az ESP32 firmware-t NEM ez fordítja, hanem a PlatformIO (platformio.ini).
#
#   cmake -S host -B build-host -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-host -j
#   ctest --test-dir build-host --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(seeder_host CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)

option(SEEDER_WITH_ISOBUS "AgIsoStack++ alapú ISOBUS réteg és szimulátor fordítása" ON)
set(AGISOSTACK_DIR "" CACHE PATH "Helyi AgIsoStack-plus-plus forrás (üres = letöltés)")
set(AGISO_IMPLEMENT_DIR "" CACHE PATH "Helyi AgIsoImplementBase forrás (üres = letöltés)")

file(GLOB CORE_SRC ${ROOT}/src/core/*.cpp)
add_library(seeder_core STATIC ${CORE_SRC})
target_include_directories(seeder_core PUBLIC ${ROOT}/include)
if(MSVC)
  target_compile_options(seeder_core PRIVATE /W4)
else()
  target_compile_options(seeder_core PRIVATE -Wall -Wextra -Wpedantic -Werror=return-type)
endif()

enable_testing()
add_executable(test_core ${ROOT}/tests/host/test_core.cpp)
target_link_libraries(test_core seeder_core)
add_test(NAME core COMMAND test_core)

if(SEEDER_WITH_ISOBUS)
  include(FetchContent)
  if(AGISOSTACK_DIR)
    FetchContent_Declare(isobus SOURCE_DIR ${AGISOSTACK_DIR})
  else()
    # ugyanaz a rögzített verzió, mint a platformio.ini-ben
    FetchContent_Declare(isobus
      GIT_REPOSITORY https://github.com/Open-Agriculture/AgIsoStack-plus-plus.git
      GIT_TAG 7518c62923f8c50c0eab045ce35b8e454d04ac15)
  endif()
  set(CAN_DRIVER "VirtualCAN" CACHE STRING "" FORCE)
  set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
  set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  # AgIsoImplementBase: a minden munkagépnél közös ISOBUS-rész (ugyanaz a verzió, mint a platformio.ini-ben).
  # Csak a forrása kell; a saját példagépe és tesztjei nem (SOURCE_SUBDIR: nincs benne CMakeLists.txt).
  if(AGISO_IMPLEMENT_DIR)
    FetchContent_Declare(agiso_implement SOURCE_DIR ${AGISO_IMPLEMENT_DIR} SOURCE_SUBDIR docs)
  else()
    FetchContent_Declare(agiso_implement
      GIT_REPOSITORY https://github.com/gunicsba/AgIsoImplementBase.git
      GIT_TAG 47e87c52314e4cb018d96fc6c0decfac5e9e33ce
      SOURCE_SUBDIR docs)
  endif()
  FetchContent_MakeAvailable(isobus agiso_implement)
  add_library(agiso_implement STATIC ${agiso_implement_SOURCE_DIR}/src/implement_runtime.cpp
                                     ${agiso_implement_SOURCE_DIR}/src/device_description.cpp)
  target_include_directories(agiso_implement PUBLIC ${agiso_implement_SOURCE_DIR}/include)
  target_link_libraries(agiso_implement PUBLIC isobus::Isobus isobus::HardwareIntegration isobus::Utility)

  file(GLOB APP_SRC ${ROOT}/src/app/*.cpp)
  add_library(seeder_app STATIC ${APP_SRC})
  target_include_directories(seeder_app PUBLIC ${ROOT}/include ${ROOT}/src/app ${ROOT}/generated ${ROOT}/protocol)
  target_link_libraries(seeder_app PUBLIC seeder_core agiso_implement)

  add_executable(test_app ${ROOT}/tests/host/test_app.cpp)
  target_link_libraries(test_app seeder_app isobus::Isobus isobus::HardwareIntegration)

  target_include_directories(test_app PRIVATE ${agiso_implement_SOURCE_DIR}/src)   # a teljes DDOP építője
  target_compile_definitions(test_app PRIVATE SEEDER_POOL_FILE="${ROOT}/generated/object_pool.iop"
                                            SEEDER_POOL_FILE_EN="${ROOT}/generated/object_pool_en.iop")
  add_test(NAME app COMMAND test_app)

  # Object pool ellenőrzése az AgIsoStack++ saját VT-szerver parserével
  add_executable(iop_check ${ROOT}/tests/host/iop_check.cpp)
  target_link_libraries(iop_check isobus::Isobus isobus::HardwareIntegration isobus::Utility)
  add_test(NAME object_pool COMMAND iop_check ${ROOT}/generated/object_pool.iop)
  add_test(NAME object_pool_en COMMAND iop_check ${ROOT}/generated/object_pool_en.iop)

  # Teljes ISOBUS-szimuláció virtuális CAN-en: saját ECU + TC szerver + VT szerver-teszt
  add_executable(isobus_sim ${ROOT}/tests/host/isobus_sim.cpp)
  target_link_libraries(isobus_sim seeder_app)
  set(_pools ${ROOT}/generated/object_pool.iop ${ROOT}/generated/object_pool_en.iop)
  # magyar terminál (a végén nyelvváltás németre → angol pool), angol, és nyelvet nem küldő terminál
  add_test(NAME isobus_sim_basic_400 COMMAND isobus_sim ${_pools} 400 120 80 hu)
  add_test(NAME isobus_sim_480 COMMAND isobus_sim ${_pools} 480 80 80 en)
  # Müller / Dammann HD12, Touch1200: négyzetes (80×80) virtuális softkey-k; és egy széles-alacsony változat
  add_test(NAME isobus_sim_hd12_square COMMAND isobus_sim ${_pools} 480 80 80 -)
  add_test(NAME isobus_sim_wide_keys COMMAND isobus_sim ${_pools} 600 100 64 hu)
  # az alap biztonsági szabályai: STOP gomb, terminál- és TC-kiesés, talajhajtás indítása leengedéssel
  add_test(NAME isobus_sim_safety COMMAND isobus_sim ${_pools} 400 120 80 hu safety)
  add_test(NAME isobus_sim_ground COMMAND isobus_sim ${_pools} 400 120 80 hu ground)
endif()

# Webes felület demószerver (opcionális, a cpp-httplib fejlécet letölti)
option(SEEDER_WEB_DEMO "Webes demószerver fordítása" OFF)
set(HTTPLIB_DIR "" CACHE PATH "Helyi cpp-httplib könyvtár (üres = letöltés)")
if(SEEDER_WITH_ISOBUS AND SEEDER_WEB_DEMO)
  if(HTTPLIB_DIR)
    set(httplib_SOURCE_DIR ${HTTPLIB_DIR})
  else()
    FetchContent_Declare(httplib GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git GIT_TAG v0.18.3)
    FetchContent_Populate(httplib)
  endif()
  add_executable(web_demo ${ROOT}/tests/host/web_demo.cpp)
  target_include_directories(web_demo PRIVATE ${httplib_SOURCE_DIR})
  target_compile_definitions(web_demo PRIVATE WEB_DIR="${ROOT}/web" POOL_FILE="${ROOT}/generated/object_pool.iop"
                                              POOL_FILE_EN="${ROOT}/generated/object_pool_en.iop")
  target_link_libraries(web_demo seeder_app isobus::Isobus isobus::HardwareIntegration)
endif()
