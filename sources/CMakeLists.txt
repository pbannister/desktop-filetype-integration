#
#	CMakeLists.txt for the Desktop filetype Integration C++ implementation.
#
#	The build tree is generated output and is written to dataflow.out/build/.
#	Warnings are treated as errors per common.in/prompts/flavors/02-cpp-conventions.md.
#
cmake_minimum_required(VERSION 3.16)
project(gnome_filetype_integration LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

add_compile_options(-Wall -Wextra -Wpedantic -Werror)
include_directories("${CMAKE_BINARY_DIR}/generated")
include_directories("${CMAKE_CURRENT_SOURCE_DIR}")
include_directories("${CMAKE_CURRENT_SOURCE_DIR}/../tests")

find_package(ZLIB REQUIRED)
find_package(PkgConfig QUIET)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/data/application-catalog.json" CATALOG_JSON)
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/data/catalog_data.cpp.in"
               "${CMAKE_CURRENT_BINARY_DIR}/catalog_data.cpp" @ONLY)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/data/capability-evidence.json" CAPABILITY_EVIDENCE_JSON)
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/data/capability_evidence_data.cpp.in"
               "${CMAKE_CURRENT_BINARY_DIR}/capability_evidence_data.cpp" @ONLY)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/data/capability-actions.json" CAPABILITY_ACTIONS_JSON)
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/data/capability_actions_data.cpp.in"
               "${CMAKE_CURRENT_BINARY_DIR}/capability_actions_data.cpp" @ONLY)

add_library(version_info STATIC version/version.cpp)
target_include_directories(version_info PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")

add_library(file_util STATIC
    util/text.cpp
    util/paths.cpp
    util/process.cpp
    util/json.cpp
    util/zip_reader.cpp)
target_include_directories(file_util PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(file_util PUBLIC ZLIB::ZLIB)

add_library(mime_index STATIC mime/mime_index.cpp)
target_include_directories(mime_index PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(mime_index PUBLIC file_util)

add_library(file_clues STATIC clues/file_clues.cpp)
target_include_directories(file_clues PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(file_clues PUBLIC mime_index file_util)

add_library(file_identifier STATIC identify/file_identifier.cpp)
target_include_directories(file_identifier PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(file_identifier PUBLIC file_clues mime_index file_util)

add_library(desktop_application STATIC desktop/desktop_application.cpp)
target_include_directories(desktop_application PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(desktop_application PUBLIC mime_index file_util)

add_library(project_context STATIC context/project_context.cpp)
target_include_directories(project_context PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(project_context PUBLIC file_util)

add_library(about_links STATIC about/about_links.cpp)
target_include_directories(about_links PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(about_links PUBLIC file_util)

add_library(application_catalog STATIC
    catalog/application_catalog.cpp
    catalog/capability_actions.cpp
    catalog/capability_evidence.cpp
    catalog/capability_verify.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/catalog_data.cpp"
    "${CMAKE_CURRENT_BINARY_DIR}/capability_actions_data.cpp"
    "${CMAKE_CURRENT_BINARY_DIR}/capability_evidence_data.cpp")
target_include_directories(application_catalog PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(application_catalog PUBLIC about_links desktop_application
    project_context file_identifier file_clues mime_index file_util)

add_library(local_discovery STATIC discovery/local_capabilities.cpp)
target_include_directories(local_discovery PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(local_discovery PUBLIC application_catalog file_util)

add_library(pdf_inspect STATIC inspect/pdf_inspector.cpp)
target_include_directories(pdf_inspect PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(pdf_inspect PUBLIC file_util)

add_library(file_launcher STATIC launch/file_launcher.cpp)
target_include_directories(file_launcher PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(file_launcher PUBLIC desktop_application mime_index file_util)

add_library(catalog_enrich STATIC enrich/catalog_enrich.cpp)
target_include_directories(catalog_enrich PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(catalog_enrich PUBLIC application_catalog file_util)

add_library(desktop_integration STATIC integration/desktop_integration.cpp)
target_include_directories(desktop_integration PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(desktop_integration PUBLIC application_catalog file_launcher
    desktop_application version_info file_util)

add_executable(filetype
    tools/main.cpp
    tools/cli.cpp
    tools/gtk_chooser.cpp)
target_link_libraries(filetype PRIVATE application_catalog local_discovery pdf_inspect
    desktop_integration catalog_enrich file_launcher file_identifier file_clues
    desktop_application about_links mime_index version_info file_util)

if(PkgConfig_FOUND)
    pkg_check_modules(GTK4 IMPORTED_TARGET gtk4)
endif()
if(TARGET PkgConfig::GTK4)
    target_link_libraries(filetype PRIVATE PkgConfig::GTK4)
    target_compile_definitions(filetype PRIVATE HAVE_GTK4=1)
else()
    message(STATUS "GTK4 development files not found: the graphical chooser is not built")
endif()

# Optional Nautilus extension (C ABI shared library). Built only when the
# libnautilus-extension development files are present.
if(PkgConfig_FOUND)
    pkg_check_modules(NAUTILUS IMPORTED_TARGET nautilus-extension)
    if(NOT TARGET PkgConfig::NAUTILUS)
        # Current Nautilus releases ship the development pkg-config module as
        # libnautilus-extension-4 rather than the legacy nautilus-extension.
        pkg_check_modules(NAUTILUS IMPORTED_TARGET libnautilus-extension-4)
    endif()
endif()
if(TARGET PkgConfig::NAUTILUS)
    add_library(filetype-nautilus MODULE nautilus/filetype_nautilus.cpp)
    set_target_properties(filetype-nautilus PROPERTIES PREFIX "")
    target_link_libraries(filetype-nautilus PRIVATE PkgConfig::NAUTILUS)
endif()

# --- tests -------------------------------------------------------------------
add_executable(json-util-test "${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/json_test.cpp")
target_link_libraries(json-util-test PRIVATE file_util)

add_executable(process-test "${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/process_test.cpp")
target_link_libraries(process-test PRIVATE file_util)

add_executable(paths-test "${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/paths_test.cpp")
target_link_libraries(paths-test PRIVATE file_util)

add_executable(text-util-test "${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/text_test.cpp")
target_link_libraries(text-util-test PRIVATE file_util)

add_executable(mime-index-test "${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/mime_index_test.cpp")
target_link_libraries(mime-index-test PRIVATE mime_index)

add_executable(clue-test "${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/clue_test.cpp")
target_link_libraries(clue-test PRIVATE file_clues file_identifier)

add_executable(identifier-test "${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/identifier_test.cpp")
target_link_libraries(identifier-test PRIVATE file_identifier)

add_executable(desktop-application-test "${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/desktop_application_test.cpp")
target_link_libraries(desktop-application-test PRIVATE desktop_application)

add_executable(application-catalog-test "${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/application_catalog_test.cpp")
target_link_libraries(application-catalog-test PRIVATE application_catalog)

add_executable(capability-actions-test "${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/capability_actions_test.cpp")
target_link_libraries(capability-actions-test PRIVATE application_catalog)

add_executable(capability-evidence-test "${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/capability_evidence_test.cpp")
target_link_libraries(capability-evidence-test PRIVATE application_catalog)

add_executable(pdf-inspect-test "${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/pdf_inspect_test.cpp")
target_link_libraries(pdf-inspect-test PRIVATE pdf_inspect)

add_executable(local-discovery-test "${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/local_discovery_test.cpp")
target_link_libraries(local-discovery-test PRIVATE local_discovery application_catalog)

add_executable(desktop-integration-test "${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/desktop_integration_test.cpp")
target_link_libraries(desktop-integration-test PRIVATE desktop_integration)

add_executable(about-links-test "${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/about_links_test.cpp")
target_link_libraries(about-links-test PRIVATE about_links application_catalog catalog_enrich)
