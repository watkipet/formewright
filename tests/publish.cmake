# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.23)

foreach(argument IN ITEMS BINARY FIXTURE OUTPUT)
  if(NOT DEFINED ${argument} OR "${${argument}}" STREQUAL "")
    message(FATAL_ERROR "Pass -D${argument}=...")
  endif()
endforeach()

set(reader_option)
if(DEFINED READER)
  list(APPEND reader_option "--reader=${READER}")
endif()

# Exercise a path containing spaces and isolate concurrent/retried test runs.
string(RANDOM LENGTH 12 ALPHABET "0123456789abcdef" run_id)
set(work "${OUTPUT}-${run_id}")
file(MAKE_DIRECTORY "${work}")

function(assert_contains content expected description)
  string(FIND "${content}" "${expected}" index)
  if(index EQUAL -1)
    message(FATAL_ERROR "${description} lacks ${expected}. Test directory: ${work}")
  endif()
endfunction()

function(run_publication content layout output expected_failure)
  execute_process(
    COMMAND "${BINARY}" publish ${reader_option} "${content}" "${layout}" "${FIXTURE}/style.xml"
      "${FIXTURE}/assets" "${output}"
    RESULT_VARIABLE status OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr
    ENCODING UTF-8
  )
  if(expected_failure STREQUAL "")
    if(NOT status STREQUAL "0" OR NOT IS_DIRECTORY "${output}")
      message(FATAL_ERROR "Publishing failed (${status}) in ${work}\n${stdout}\n${stderr}")
    endif()
  else()
    if(NOT status STREQUAL "1" OR EXISTS "${output}")
      message(FATAL_ERROR "Expected publication failure (${status}) in ${work}\n${stdout}\n${stderr}")
    endif()
    assert_contains("${stderr}" "${expected_failure}" "Publication diagnostic")
  endif()
  file(GLOB staging "${output}.in-progress-*")
  if(staging)
    message(FATAL_ERROR "Publishing left a staging directory: ${staging}")
  endif()
endfunction()

set(published "${work}/published")
set(layout_input "${FIXTURE}/layout.xml")
if(READER STREQUAL "peachpup")
  file(READ "${layout_input}" explicit_flow)
  string(REPLACE "<layout>" "<layout mode=\"flow\">" explicit_flow "${explicit_flow}")
  set(layout_input "${work}/flow.xml")
  file(WRITE "${layout_input}" "${explicit_flow}")
endif()
run_publication("${FIXTURE}/content.md" "${layout_input}" "${published}" "")

file(READ "${published}/index.html" html)
foreach(expected IN ITEMS
    "<title>Publishing example</title>"
    "<h1 id=\"intro\">Introduction</h1>"
    "<a href=\"#picture\">"
    "The Greek letter Δ survives in print."
    "<figure id=\"picture\">"
    "<figure id=\"flow\">"
    "src=\"assets/rectangle.svg\""
    "src=\"assets/flow.svg\""
    "width:60mm"
    "width:75mm"
    "<h2 id=\"data\">Data</h2>"
    "<table>"
    "<td>Plum</td>"
    "<pre><code>publish example</code></pre>"
    "href=\"style.css\"")
  assert_contains("${html}" "${expected}" "HTML output")
endforeach()

file(READ "${published}/style.css" css)
foreach(expected IN ITEMS "font-size: 11pt" "#20242A" "#274A85" "#2055A4")
  assert_contains("${css}" "${expected}" "Generated CSS")
endforeach()

foreach(asset IN ITEMS rectangle.svg flow.svg)
  file(SHA256 "${FIXTURE}/assets/${asset}" authored)
  file(SHA256 "${published}/assets/${asset}" deployed)
  if(NOT authored STREQUAL deployed)
    message(FATAL_ERROR "Published asset differs from the fixture: ${asset}")
  endif()
endforeach()

file(READ "${published}/asset-copy.mmd" asset_graph)
assert_contains("${asset_graph}" "[\"flow.svg\"]" "Generated asset copy graph")
assert_contains("${asset_graph}" "[\"rectangle.svg\"]" "Generated asset copy graph")
assert_contains("${asset_graph}" "[\"collect-results\"]" "Generated asset collector")

execute_process(COMMAND "${BINARY}" --inspect prepare stage-assets batch
  RESULT_VARIABLE inspect_status OUTPUT_VARIABLE asset_batch ERROR_VARIABLE inspect_error)
if(NOT inspect_status STREQUAL "0")
  message(FATAL_ERROR "Asset batch inspection failed: ${inspect_error}")
endif()
assert_contains("${asset_batch}" "agent.graph -> execute.graph" "Agent emits the collection block directly")
assert_contains("${asset_batch}" "agent.graph -> output.graph" "Agent exposes the collection block for inspection")
assert_contains("${asset_batch}" "factory.block -> agent.factory" "Saved graph wires the factory into the agent")

file(READ "${published}/pandoc.xml" ast)
assert_contains("${ast}" "<Pandoc api-version=" "Pandoc intermediate")
assert_contains("${ast}" "<CodeBlock id=\"flow\"" "Pandoc Mermaid source")

file(READ "${published}/publication.xml" normalized)
assert_contains("${normalized}" "<Figure id=\"flow\">" "Shared intermediate")
assert_contains("${normalized}" "<Link href=\"#picture\">" "Shared intermediate")
assert_contains("${normalized}" "width=\"75mm\"" "Shared intermediate geometry")

file(READ "${published}/docbook.xml" docbook)
assert_contains("${docbook}" "http://docbook.org/ns/docbook" "DocBook intermediate")
assert_contains("${docbook}" "xml:id=\"picture\"" "DocBook figure")
assert_contains("${docbook}" "xml:id=\"flow\"" "DocBook Mermaid figure")
assert_contains("${docbook}" "linkend=\"picture\"" "DocBook reference")

set(expected_pdf_text
    "Publishing example Introduction A reproducible publication with a local link and peachpup. The Greek letter Δ survives in print. A blue rectangle Author Publish Publishing flow Data Name Count Plum 1 publish example")
foreach(path IN ITEMS direct docbook)
  file(READ "${published}/${path}.fo" fo)
  assert_contains("${fo}" "internal-destination=\"picture\"" "${path} FO link")
  assert_contains("${fo}" "id=\"picture\"" "${path} FO destination")
  if(path STREQUAL "direct")
    assert_contains("${fo}" "text-align=\"right\"" "Direct FO column alignment")
    assert_contains("${fo}" "text-align=\"from-table-column()\"" "Direct FO cell alignment")
  endif()
  file(READ "${published}/${path}.pdf" magic LIMIT 5 HEX)
  if(NOT magic STREQUAL "255044462d") # %PDF-
    message(FATAL_ERROR "${path}.pdf lacks a PDF header")
  endif()
  file(READ "${published}/${path}.txt" extracted)
  string(REGEX REPLACE "[ \t\r\n]+" " " extracted "${extracted}")
  string(STRIP "${extracted}" extracted)
  if(NOT extracted STREQUAL expected_pdf_text)
    message(FATAL_ERROR "Unexpected ${path} PDF text: ${extracted}. Test directory: ${work}")
  endif()
endforeach()
file(READ "${published}/verification.txt" verification)
assert_contains("${verification}" "same normalized text" "PDF parity report")

execute_process(COMMAND "${BINARY}" --inspect
  RESULT_VARIABLE status OUTPUT_VARIABLE graph ERROR_VARIABLE diagnostic ENCODING UTF-8)
if(NOT status STREQUAL "0")
  message(FATAL_ERROR "Graph inspection failed (${status}): ${diagnostic}")
endif()
foreach(expected IN ITEMS
    "Formewright application [Formewright application"
    "fixed [Fixed publication"
    "prepare [Shared publication preparation"
    "parse.ast -> normalize.ast"
    "prepare.document -> html.document"
    "prepare.document -> direct.document"
    "prepare.document -> docbook.document"
    "direct.pdf -> verify.direct"
    "docbook.pdf -> verify.docbook"
    "verify.report -> output.report")
  assert_contains("${graph}" "${expected}" "Generated graph description")
endforeach()

execute_process(COMMAND "${BINARY}" --inspect docbook
  RESULT_VARIABLE status OUTPUT_VARIABLE subtree ERROR_VARIABLE diagnostic ENCODING UTF-8)
if(NOT status STREQUAL "0")
  message(FATAL_ERROR "DocBook block inspection failed (${status}): ${diagnostic}")
endif()
foreach(expected IN ITEMS "DocBook PDF output [DocBook PDF output"
    "to-docbook [Generate DocBook 5" "to-fo [Apply DocBook XSL stylesheets"
    "to-fo.fo -> render.fo")
  assert_contains("${subtree}" "${expected}" "DocBook block drill-down")
endforeach()
if(subtree MATCHES "Formewright publication|Shared publication preparation")
  message(FATAL_ERROR "Drill-down included blocks outside the requested DocBook subtree")
endif()

execute_process(COMMAND "${BINARY}" --mermaid
  RESULT_VARIABLE status OUTPUT_VARIABLE diagram ERROR_VARIABLE diagnostic ENCODING UTF-8)
if(NOT status STREQUAL "0")
  message(FATAL_ERROR "Graph export failed (${status}): ${diagnostic}")
endif()
foreach(expected IN ITEMS "flowchart LR" "[\"Formewright application\"]"
                          "[\"publication\"]" "[\"fixed\"]" "[\"normalize\"]"
                          "[\"direct\"]" "[\"docbook\"]" "[\"verify\"]" " --> ")
  assert_contains("${diagram}" "${expected}" "Generated Mermaid graph")
endforeach()

file(READ "${FIXTURE}/content.md" content)
string(REPLACE "(#picture)" "(#missing-section)" invalid_content "${content}")
file(WRITE "${work}/invalid-reference.md" "${invalid_content}")
run_publication("${work}/invalid-reference.md" "${FIXTURE}/layout.xml"
                "${work}/invalid-reference" "Unresolved reference #missing-section")

# The SVG still satisfies the independent width and height ranges. Only the new ratio is invalid.
file(READ "${FIXTURE}/layout.xml" layout)
string(REPLACE "min-ratio=\"1.8\"" "min-ratio=\"2.1\"" invalid_layout "${layout}")
file(WRITE "${work}/invalid-ratio.xml" "${invalid_layout}")
run_publication("${FIXTURE}/content.md" "${work}/invalid-ratio.xml"
                "${work}/invalid-ratio" "Unsatisfied figure geometry for picture")

file(REMOVE_RECURSE "${work}")
