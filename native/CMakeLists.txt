cmake_minimum_required(VERSION 3.24)
project(Graphloom VERSION 2.0.0 LANGUAGES CXX)
# Optional override for generators that decode a localized MSVC prefix incorrectly.
set(MERMAID_SHOWINCLUDES_PREFIX "" CACHE STRING "Override MSVC include dependency prefix")
if(MERMAID_SHOWINCLUDES_PREFIX)
  set(CMAKE_CL_SHOWINCLUDES_PREFIX "${MERMAID_SHOWINCLUDES_PREFIX}")
endif()

if(NOT WIN32 OR NOT MSVC)
  message(FATAL_ERROR "The COM add-in requires Windows, MSVC and ATL.")
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# A self-contained native DLL; no separate VC runtime installation is needed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(WEBVIEW2_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.cache/webview2" CACHE PATH "WebView2 SDK")
set(JSON_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.cache/include" CACHE PATH "nlohmann headers")
if(NOT EXISTS "${WEBVIEW2_SDK_DIR}/build/native/include/WebView2.h" OR
   NOT EXISTS "${JSON_INCLUDE_DIR}/nlohmann/json.hpp")
  message(FATAL_ERROR "Run native/scripts/restore.ps1 to restore pinned dependencies.")
endif()
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
  set(NATIVE_ARCH x64)
else()
  set(NATIVE_ARCH x86)
endif()
# The ribbon button shows the same mermaid logo as the Office.js build instead of an
# Office built-in glyph. The resource compiler embeds assets/icon-32.png as-is (see
# src/MermaidIcon.rc), so no copy of the artwork has to be kept in sync.
set(MERMAID_ASSET_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../assets")
if(NOT EXISTS "${MERMAID_ASSET_DIR}/icon-32.png")
  message(FATAL_ERROR "assets/icon-32.png is missing; the ribbon button would have no icon.")
endif()
enable_language(RC)

add_library(mermaid_core STATIC src/Protocol.cpp src/OfficeHost.cpp)
target_include_directories(mermaid_core PUBLIC src "${JSON_INCLUDE_DIR}")
target_compile_definitions(mermaid_core PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00)
target_compile_options(mermaid_core PUBLIC /utf-8 /W4 /EHsc /permissive- /Zi)
target_link_options(mermaid_core INTERFACE /DEBUG)
target_link_libraries(mermaid_core PUBLIC
  ole32 oleaut32 uuid crypt32 shlwapi xmllite gdi32 user32 windowscodecs)

add_library(MermaidOfficeAddin SHARED
  src/Addin.cpp src/BrowserControl.cpp src/Module.cpp src/MermaidIcon.rc src/MermaidOffice.def)
target_include_directories(MermaidOfficeAddin PRIVATE
  "${WEBVIEW2_SDK_DIR}/build/native/include" "${MERMAID_ASSET_DIR}")
set_source_files_properties(src/MermaidIcon.rc PROPERTIES
  OBJECT_DEPENDS "${MERMAID_ASSET_DIR}/icon-32.png")
target_compile_definitions(MermaidOfficeAddin PRIVATE _WINDLL _ATL_APARTMENT_THREADED _ATL_NO_AUTOMATIC_NAMESPACE)
target_link_libraries(MermaidOfficeAddin PRIVATE mermaid_core
  "${WEBVIEW2_SDK_DIR}/build/native/${NATIVE_ARCH}/WebView2LoaderStatic.lib" version)
set_target_properties(MermaidOfficeAddin PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/artifacts/${NATIVE_ARCH}/$<0:>")
add_executable(MermaidRuntimeProbe src/RuntimeProbe.cpp)
target_include_directories(MermaidRuntimeProbe PRIVATE "${WEBVIEW2_SDK_DIR}/build/native/include")
target_compile_definitions(MermaidRuntimeProbe PRIVATE UNICODE _UNICODE)
target_link_libraries(MermaidRuntimeProbe PRIVATE
  "${WEBVIEW2_SDK_DIR}/build/native/${NATIVE_ARCH}/WebView2LoaderStatic.lib" version ole32 shlwapi)
set_target_properties(MermaidRuntimeProbe PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/artifacts/${NATIVE_ARCH}/$<0:>")

include(CTest)
if(BUILD_TESTING)
  add_executable(native-tests tests/ProtocolTests.cpp)
  target_link_libraries(native-tests PRIVATE mermaid_core)
  add_test(NAME native-protocol COMMAND native-tests)
  add_executable(native-focus-tests tests/BrowserControlTests.cpp src/BrowserControl.cpp)
  target_include_directories(native-focus-tests PRIVATE "${WEBVIEW2_SDK_DIR}/build/native/include")
  target_compile_definitions(native-focus-tests PRIVATE _ATL_APARTMENT_THREADED _ATL_NO_AUTOMATIC_NAMESPACE)
  target_link_libraries(native-focus-tests PRIVATE mermaid_core
    "${WEBVIEW2_SDK_DIR}/build/native/${NATIVE_ARCH}/WebView2LoaderStatic.lib" version)
  add_test(NAME native-focus COMMAND native-focus-tests)
  add_executable(office-smoke tests/OfficeSmoke.cpp)
  target_link_libraries(office-smoke PRIVATE mermaid_core dbghelp)
  # Deliberately not registered with CTest: this opens real Office applications.
endif()
install(TARGETS MermaidOfficeAddin MermaidRuntimeProbe RUNTIME DESTINATION ${NATIVE_ARCH})
install(DIRECTORY artifacts/web/ DESTINATION web)
