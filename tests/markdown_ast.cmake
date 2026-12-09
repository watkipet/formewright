# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.23)

foreach(argument IN ITEMS BINARY PANDOC FIXTURE OUTPUT)
  if(NOT DEFINED ${argument} OR "${${argument}}" STREQUAL "")
    message(FATAL_ERROR "Pass -D${argument}=...")
  endif()
endforeach()

string(RANDOM LENGTH 12 ALPHABET "0123456789abcdef" run_id)
set(work "${OUTPUT}-${run_id}")
file(MAKE_DIRECTORY "${work}")

function(run_reader reader source output)
  set(option)
  if(reader STREQUAL "pandoc")
    set(option "--reader=pandoc")
  endif()
  execute_process(
    COMMAND "${BINARY}" markdown-ast ${option} "${source}"
    RESULT_VARIABLE status OUTPUT_FILE "${output}" ERROR_VARIABLE diagnostic
    ENCODING UTF-8
  )
  if(NOT status STREQUAL "0")
    message(FATAL_ERROR "${reader} could not read ${source} (${status})\n${diagnostic}\nTest directory: ${work}")
  endif()
endfunction()

function(decode_ast xml json)
  execute_process(
    COMMAND "${PANDOC}" --from=xml --to=json "--output=${json}" "${xml}"
    RESULT_VARIABLE status ERROR_VARIABLE diagnostic ENCODING UTF-8
  )
  if(NOT status STREQUAL "0")
    message(FATAL_ERROR "Pandoc could not decode ${xml} (${status})\n${diagnostic}")
  endif()
endfunction()

function(compare_with_pandoc name source)
  set(native "${work}/${name}.native")
  set(oracle "${work}/${name}.pandoc")
  run_reader(peachpup "${source}" "${native}.xml")
  run_reader(pandoc "${source}" "${oracle}.xml")
  decode_ast("${native}.xml" "${native}.json")
  decode_ast("${oracle}.xml" "${oracle}.json")
  file(READ "${native}.json" actual)
  file(READ "${oracle}.json" expected)
  if(NOT actual STREQUAL expected)
    message(FATAL_ERROR "Different ASTs for ${name}. Compare ${native}.json and ${oracle}.json.")
  endif()
endfunction()

function(assert_contains content expected description)
  string(FIND "${content}" "${expected}" position)
  if(position EQUAL -1)
    message(FATAL_ERROR "${description} lacks ${expected}. Test directory: ${work}")
  endif()
endfunction()

function(expect_failure name source)
  execute_process(
    COMMAND "${BINARY}" markdown-ast "${source}"
    RESULT_VARIABLE status OUTPUT_VARIABLE xml ERROR_VARIABLE diagnostic
    ENCODING UTF-8
  )
  if(NOT status STREQUAL "1" OR diagnostic STREQUAL "" OR NOT xml STREQUAL "")
    message(FATAL_ERROR "${name} must fail without XML and describe the error (${status})\n${xml}\n${diagnostic}")
  endif()
endfunction()

compare_with_pandoc(publication "${FIXTURE}/content.md")
file(READ "${work}/publication.native.xml" publication)
foreach(expected IN ITEMS "<Pandoc api-version=" "<MetaInlines>Publishing example</MetaInlines>"
    "<Figure" "<CodeBlock" "<TableHead>" "AlignRight")
  assert_contains("${publication}" "${expected}" "Native publication AST")
endforeach()

file(WRITE "${work}/metadata and headings.md" [=[
---
title: "An *example*"
author: Ada Lovelace
draft: false
---

# Repeated *heading*

Repeated heading
----------------
]=])
compare_with_pandoc(headings "${work}/metadata and headings.md")
file(READ "${work}/headings.native.xml" headings)
assert_contains("${headings}" "id=\"repeated-heading-1\"" "Generated duplicate heading identifier")

set(inline_fixture [=[
A _plain_ word, **strong**, `<&>`, and a
soft break with 2 &lt; 5.@hardbreak@
Hard break and [a link](https://example.org/?a=1&b=2 "A title").

A [reference][Example label].

[example label]: <https://example.org/reference> "Reference title"

![A *figure*](assets/rectangle.svg "Figure title"){#another width=30mm}
]=])
string(REPLACE "@hardbreak@" "  " inline_fixture "${inline_fixture}")
file(WRITE "${work}/inline.md" "${inline_fixture}")
compare_with_pandoc(inline "${work}/inline.md")
file(READ "${work}/inline.native.xml" inline)
foreach(expected IN ITEMS "<Emph>plain</Emph>" "<Strong>strong</Strong>"
    "<SoftBreak" "<LineBreak" "href=\"https://example.org/reference\"" "width=\"30mm\"")
  assert_contains("${inline}" "${expected}" "Native inline AST")
endforeach()

file(WRITE "${work}/structures.md" [=[
> A quote with *emphasis*.

- First
- Second

3. Start
4. Continue

~~~{.cpp #snippet label="Build example"}
std::cout << "x & y";
~~~

| Left |  | Third |
| :--- | :---: | ---: |
| 10 | | 30 |
]=])
compare_with_pandoc(structures "${work}/structures.md")
file(READ "${work}/structures.native.xml" structures)
foreach(expected IN ITEMS "<BlockQuote>" "<BulletList>" "<OrderedList"
    "start=\"3\"" "class=\"cpp\"" "AlignCenter")
  assert_contains("${structures}" "${expected}" "Native block AST")
endforeach()

string(ASCII 239 187 191 utf8_bom)
file(WRITE "${work}/crlf.md" "${utf8_bom}# A heading\r\n\r\nCafé and its résumé.\r\n")
compare_with_pandoc(crlf "${work}/crlf.md")

file(WRITE "${work}/composition.md" [=[
---
"title": Markdown composition
author: [Ada, Grace]
---

# 40. a_b + & ? Word -- a!

# #

> A quote
with lazy continuation.

- First
  - Nested
  - Still nested
- Second

~~~python {#example .tested}
print("hello")
~~~

The following line belongs to this paragraph.
[inline text]: this is not a reference definition

A [forward link][target].

[target]: <https://example.org/resource>

| First | Second |
| ----- | -----: |
| One   | 1      |
| Two   | 2      |
| Three | 3      |
| Four  | 4      |
]=])
compare_with_pandoc(composition "${work}/composition.md")

file(WRITE "${work}/unclosed-metadata.md" "---\ntitle: Missing closing delimiter\n")
expect_failure("Unclosed front matter" "${work}/unclosed-metadata.md")
string(ASCII 195 40 invalid_utf8)
file(WRITE "${work}/invalid-utf8.md" "Invalid UTF-8 ${invalid_utf8}\n")
expect_failure("Invalid UTF-8" "${work}/invalid-utf8.md")
string(ASCII 1 invalid_xml)
file(WRITE "${work}/invalid-xml.md" "Invalid XML character ${invalid_xml}\n")
expect_failure("Invalid XML character" "${work}/invalid-xml.md")

foreach(view IN ITEMS inspect mermaid)
  foreach(reader IN ITEMS peachpup pandoc)
    execute_process(COMMAND "${BINARY}" "--${view}" "--reader=${reader}" prepare parse
      RESULT_VARIABLE status OUTPUT_VARIABLE "${reader}_graph" ERROR_VARIABLE diagnostic ENCODING UTF-8)
    if(NOT status STREQUAL "0")
      message(FATAL_ERROR "Markdown block ${view} failed for ${reader} (${status}): ${diagnostic}")
    endif()
  endforeach()
  if(NOT peachpup_graph STREQUAL pandoc_graph)
    message(FATAL_ERROR "Markdown block ${view} changed with the selected reader")
  endif()
  if(view STREQUAL "inspect")
    foreach(expected IN ITEMS "read [" "convert [" "write [" "normalize ["
        "front-matter [" "metadata [" "body [" "assemble [")
      assert_contains("${peachpup_graph}" "${expected}" "Markdown block drill-down")
    endforeach()
  endif()
endforeach()

file(REMOVE_RECURSE "${work}")
