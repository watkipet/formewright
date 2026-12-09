cmake_minimum_required(VERSION 3.23)
project(Formewright LANGUAGES CXX)
include(CTest)

set(PEACHPUP_RUNTIME_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/../peachpup.runtime"
    CACHE PATH "Checkout of watkipet/peachpup.runtime")
if(NOT TARGET PeachPup::Runtime)
  add_subdirectory("${PEACHPUP_RUNTIME_SOURCE}" peachpup-runtime EXCLUDE_FROM_ALL)
endif()

find_program(FORMEWRIGHT_PANDOC pandoc REQUIRED)
find_program(FORMEWRIGHT_JAVA java REQUIRED)
find_program(FORMEWRIGHT_XSLTPROC xsltproc REQUIRED)
find_program(FORMEWRIGHT_PDFTOTEXT pdftotext REQUIRED)
set(FORMEWRIGHT_MERMAID_NODE "" CACHE FILEPATH "Optional Node executable for Mermaid CLI")
set(FORMEWRIGHT_MERMAID_JS "" CACHE FILEPATH "Optional installed Mermaid CLI src/cli.js")
set(FORMEWRIGHT_SAXON_JAR "" CACHE FILEPATH "Saxon-HE jar from its Java distribution")
set(FORMEWRIGHT_DOCBOOK_FO "" CACHE FILEPATH "DocBook namespaced fo/docbook.xsl")
set(FORMEWRIGHT_FOP_HOME "" CACHE PATH "FOP distribution directory containing build/ and lib/")
foreach(file IN ITEMS "${FORMEWRIGHT_SAXON_JAR}" "${FORMEWRIGHT_DOCBOOK_FO}"
                      "${FORMEWRIGHT_FOP_HOME}/build")
  if(NOT EXISTS "${file}")
    message(FATAL_ERROR "Set FORMEWRIGHT_SAXON_JAR, FORMEWRIGHT_DOCBOOK_FO and FORMEWRIGHT_FOP_HOME")
  endif()
endforeach()
if(FORMEWRIGHT_MERMAID_NODE OR FORMEWRIGHT_MERMAID_JS)
  if(NOT EXISTS "${FORMEWRIGHT_MERMAID_NODE}" OR NOT EXISTS "${FORMEWRIGHT_MERMAID_JS}")
    message(FATAL_ERROR "Set both FORMEWRIGHT_MERMAID_NODE and FORMEWRIGHT_MERMAID_JS")
  endif()
endif()
configure_file(cmake/tools.hpp.in generated/tools.hpp @ONLY)
add_executable(formewright
  src/main.cpp
  src/publishing.cpp
  src/parallel_map.cpp
  src/markdown_graph.cpp
  src/markdown_source.cpp
  src/markdown_metadata.cpp
  src/markdown_body.cpp
  src/markdown_inline.cpp
  src/markdown_containers.cpp)
if(WIN32)
  target_sources(formewright PRIVATE src/process_windows.cpp)
else()
  target_sources(formewright PRIVATE src/process_posix.cpp)
endif()
target_include_directories(formewright PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(formewright PRIVATE PeachPup::Runtime)
if(BUILD_TESTING)
  add_test(NAME formewright.publish
    COMMAND "${CMAKE_COMMAND}" "-DBINARY=$<TARGET_FILE:formewright>"
      "-DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixture"
      "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/publication test"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/publish.cmake")
  add_test(NAME formewright.publish-native
    COMMAND "${CMAKE_COMMAND}" "-DBINARY=$<TARGET_FILE:formewright>"
      "-DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixture"
      "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/native publication test" -DREADER=peachpup
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/publish.cmake")
  add_test(NAME formewright.markdown-ast
    COMMAND "${CMAKE_COMMAND}" "-DBINARY=$<TARGET_FILE:formewright>"
      "-DPANDOC=${FORMEWRIGHT_PANDOC}"
      "-DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixture"
      "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/markdown ast test"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/markdown_ast.cmake")
endif()
