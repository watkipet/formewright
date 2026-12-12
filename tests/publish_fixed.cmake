# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.23)

string(RANDOM LENGTH 12 ALPHABET "0123456789abcdef" run_id)
set(work "${OUTPUT}-${run_id}")
file(MAKE_DIRECTORY "${work}/assets")
file(WRITE "${work}/content.xml" "<content><run id='a'>First page</run><run id='b'>Second page Δ</run></content>")
file(WRITE "${work}/style.xml" "<style><face id='body' family='Helvetica' size='16' color='#222222'/></style>")
set(layout [=[
<layout mode="fixed" title="Fixed proof" xmlns:svg="http://www.w3.org/2000/svg">
  <page id="first" label="First" width="360" height="240">
    <svg:path fill="#006699" d="M30 45 H120 V60 H30 Z"/>
    <place ref="a" face="body" x="30" y="30"/>
  </page>
  <page id="second" label="Second" width="320" height="210">
    <place ref="b" face="body" x="30" y="30"/>
  </page>
</layout>
]=])
file(WRITE "${work}/layout.xml" "${layout}")
execute_process(COMMAND "${BINARY}" --inspect fixed assemble
  RESULT_VARIABLE status OUTPUT_VARIABLE view ERROR_VARIABLE diagnostic)
if(NOT status STREQUAL "0" OR NOT view MATCHES "Validate and assemble fixed pages" OR view MATCHES "Read Markdown")
  message(FATAL_ERROR "Fixed assembly inspection failed: ${view}\n${diagnostic}")
endif()

execute_process(COMMAND "${BINARY}" publish --reader=peachpup "${work}/content.xml" "${work}/layout.xml"
  "${work}/style.xml" "${work}/assets" "${work}/published"
  RESULT_VARIABLE status ERROR_VARIABLE diagnostic)
if(NOT status STREQUAL "0")
  message(FATAL_ERROR "Fixed publication failed: ${diagnostic}")
endif()

file(READ "${work}/published/index.html" html)
if(NOT html MATCHES "viewBox=\"0 0 360 240\"" OR NOT html MATCHES "Second page Δ")
  message(FATAL_ERROR "HTML lost the fixed page dimensions or Unicode text")
endif()
execute_process(COMMAND "${PDFTOTEXT}" "${work}/published/direct.pdf" -
  RESULT_VARIABLE status OUTPUT_VARIABLE text ENCODING UTF-8)
string(ASCII 12 page_break)
if(NOT status STREQUAL "0" OR NOT text MATCHES "First page[^A-Za-z]*${page_break}Second page Δ")
  message(FATAL_ERROR "Fixed PDF lost its page break or Unicode text: ${text}")
endif()

string(REPLACE "<svg:path" "<svg:script>throw 1</svg:script><svg:path" invalid "${layout}")
file(WRITE "${work}/invalid.xml" "${invalid}")
execute_process(COMMAND "${BINARY}" publish "${work}/content.xml" "${work}/invalid.xml"
  "${work}/style.xml" "${work}/assets" "${work}/rejected"
  RESULT_VARIABLE status ERROR_VARIABLE diagnostic)
if(NOT status STREQUAL "1" OR EXISTS "${work}/rejected" OR NOT diagnostic MATCHES "svg:script")
  message(FATAL_ERROR "The fixed publisher must reject scripts and leave no published directory: ${diagnostic}")
endif()

string(REPLACE "mode=\"fixed\"" "mode=\"other\"" unknown_layout "${layout}")
file(WRITE "${work}/unknown.xml" "${unknown_layout}")
execute_process(COMMAND "${BINARY}" publish "${work}/missing-content" "${work}/unknown.xml"
  "${work}/style.xml" "${work}/assets" "${work}/unknown"
  RESULT_VARIABLE status ERROR_VARIABLE diagnostic)
if(NOT status STREQUAL "1" OR EXISTS "${work}/unknown" OR NOT diagnostic MATCHES "Expected a layout element")
  message(FATAL_ERROR "The publisher must reject an unsupported layout mode before reading content: ${diagnostic}")
endif()
file(REMOVE_RECURSE "${work}")
