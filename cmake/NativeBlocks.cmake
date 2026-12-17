# SPDX-License-Identifier: Apache-2.0
# Map the saved graph's binding keys to the translation units defining their kernels.
set(graph "${CMAKE_CURRENT_SOURCE_DIR}/graphs/application.ppgraph")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${graph}")
file(STRINGS "${graph}" bindings REGEX "^binding \"formewright[.]")
set(sources)
foreach(binding IN LISTS bindings)
  string(REGEX MATCH "formewright[.][^\"]+" key "${binding}")
  if(key MATCHES "^formewright[.]markdown[.](body|metadata)[.]")
    set(unit "markdown_${CMAKE_MATCH_1}")
  elseif(key MATCHES "^formewright[.]markdown[.](collect-lines|normalize-line|front-matter[.].*|assemble)$")
    set(unit markdown_graph)
  else()
    set(unit publishing)
  endif()
  list(APPEND sources "${key}=src/${unit}.cpp")
endforeach()
list(REMOVE_DUPLICATES sources)

# A clone must reproduce the module's sources and build recipe.
set(FORMEWRIGHT_SOURCE_GIT "https://github.com/watkipet/formewright.git"
    CACHE STRING "Credential-free source URL for clean builds (empty for local editing)")
set(repository)
if(FORMEWRIGHT_SOURCE_GIT AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
  find_package(Git QUIET)
  if(Git_FOUND)
    get_target_property(inputs formewright_blocks SOURCES)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${inputs})
    execute_process(COMMAND "${GIT_EXECUTABLE}" --no-optional-locks status --porcelain
                            -- CMakeLists.txt cmake graphs src
      WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" RESULT_VARIABLE status OUTPUT_VARIABLE changes)
    if(status EQUAL 0 AND changes STREQUAL "")
      set(repository GIT "${FORMEWRIGHT_SOURCE_GIT}")
    endif()
  endif()
endif()

set(build_options "PEACHPUP_RUNTIME_SOURCE=${PEACHPUP_RUNTIME_SOURCE}"
                  "FORMEWRIGHT_SOURCE_GIT=${FORMEWRIGHT_SOURCE_GIT}")
foreach(tool IN ITEMS PANDOC JAVA XSLTPROC PDFTOTEXT UNICODE_FONT MERMAID_NODE MERMAID_JS
                      SAXON_JAR DOCBOOK_FO FOP_HOME)
  list(APPEND build_options "FORMEWRIGHT_${tool}=${FORMEWRIGHT_${tool}}")
endforeach()
peachpup_native_sources(formewright_blocks ${repository} SOURCES ${sources} OPTIONS ${build_options})
