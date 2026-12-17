# Publishing with PeachPup blocks

The publication is a composite PeachPup block. It prepares one shared Pandoc XML document, then feeds HTML, direct XSL-FO and DocBook branches. PDF verification compares the rendered text. A publication appears at the requested output directory after all branches succeed.

## Build and inspect

Use CMake 3.23 or newer, GNU Make, a C++20 compiler, JDK 17 or newer, and the tools listed below. The runtime checkout can be adjacent to Formewright or supplied explicitly through `PEACHPUP_RUNTIME_SOURCE`.

```sh
git clone https://github.com/watkipet/peachpup.runtime.git ../peachpup.runtime
git -C ../peachpup.runtime checkout 9ed2edf6e27d671559cb1a3e2f5145e35677a98e

cmake -S . -B build -G "Unix Makefiles" \
  -DFORMEWRIGHT_SAXON_JAR=/path/to/saxon/saxon-he-12.10.jar \
  -DFORMEWRIGHT_DOCBOOK_FO=/path/to/docbook-xsl-ns/fo/docbook.xsl \
  -DFORMEWRIGHT_FOP_HOME=/path/to/fop-2.12/fop
cmake --build build
ctest --test-dir build --output-on-failure

build/formewright --inspect
build/formewright --inspect docbook validate
build/formewright --inspect prepare parse
build/formewright --mermaid > build/publication-graph.mmd
build/formewright publish tests/fixture/content.md tests/fixture/layout.xml \
  tests/fixture/style.xml tests/fixture/assets build/example
```

`publish` expects an existing parent directory and a new output directory. Open `index.html` for HTML and `direct.pdf` or `docbook.pdf` for print. The same directory contains the Pandoc AST, extracted Mermaid sources, normalized publication XML, DocBook, both XSL-FO files and the parity report. Inspect and Mermaid-export accept paths of child names to show just the selected subtree. Formewright generates these views from the saved graph.

## View the graph in a browser

```sh
build/formewright --web
build/formewright --web fixed
build/formewright publish --web tests/fixture/content.md tests/fixture/layout.xml \
  tests/fixture/style.xml tests/fixture/assets build/example
```

Run `--web` on its own to browse the application graph, including its reflow and fixed-page branches, without publishing. Add a child path to open a subtree directly. The terminal commands `--inspect` and `--mermaid` accept the same paths. Search for a block or double-click a card to drill into its children. Select a block to inspect its ports and connections. Drag the graph to pan and use the controls to zoom or fit the view. The publishing command starts the viewer before execution and leaves it available after a successful publication. Press Ctrl+C to stop serving. Use `--web-no-open` to print the loopback URL and open it yourself.

Search for **Make a Markdown line block**, **Make a metadata scalar block**, or **Make an SVG copy block**. Open a match to see the template wired into **Modify block properties**. Select the template and choose **Open stored block** to inspect its contract and, where present, its parameters and operation. Each factory is part of the saved graph. Individual SVG copy tasks for a publication appear in the generated `asset-copy.mmd`.

## Load and edit the application graph

[The PeachPup text graph](../graphs/application.ppgraph) is the source for Formewright’s fixed wiring, including publication, Markdown AST output, and draft inspection. The executable loads the text codec, deserializes the graph, resolves each native binding, then requests the outputs for the selected command. The graph names block instances and records their typed ports and connections. The C++ project library supplies the native operations named in its binding records.

Search the text graph for `Make a Markdown line block`, `Make a heading draft block`, or `Markdown draft factories` to inspect the definitions directly. Each factory contains the template reference, typed replacement inputs, and the modifier wiring. Use `--inspect prepare parse convert body` to inspect how the application passes the draft factories to the parser.

Keep `application.ppgraph`, the `peachpup_graph_text` codec module, and the `formewright_blocks` project module beside the executable. CMake places them there. Set `FORMEWRIGHT_GRAPH` to the path of a graph you want to try without rebuilding, or `FORMEWRIGHT_BLOCK_LIBRARY` to select a different location for the project module. Inspection and Mermaid export use the saved graph and codec. The project library is loaded for execution and for source editing in compatible browser viewers.

### Edit a native block

The runtime revision pinned above includes the native source editor. Older checkouts without `peachpup_native_sources` support read-only graph inspection. Rebuild Formewright, launch `--web` or `publish --web`, select a Formewright kernel, and choose **Edit source**. The editor opens the C++ file that defines that binding. Several bindings share each file. **Apply changes** rebuilds `formewright_blocks` with the configured runtime and publishing tool paths. The running viewer loads the validated library. Run a new publication to regenerate output after rebuilding the deployed module.

For a clean Git checkout, CMake records the Formewright repository URL and commit. Set `FORMEWRIGHT_SOURCE_GIT` to a credential-free clone URL for a fork or an empty value for local editing. Reconfigure after committing local changes. When the build inputs have local changes at configure time, the helper records local source paths. Check the displayed workspace before applying. PeachPup commits Git edits in its own checkout and writes local edits directly to the displayed source file.

The Pandoc binding is an alternate kernel on the saved Markdown composite. Both readers share its layout. The in-process reader evaluates the composite’s saved children. Formewright supplies the staging directory at startup, so the saved graph is reusable across publications.

## Markdown readers

Publishing defaults to the Pandoc Markdown reader. Use `publish --reader=peachpup` to select the in-process reader. Both implementations use the same file input and Pandoc XML AST output, and both expose the same generated drill-down. The PeachPup reader exposes an enumerable. Each advance reads one source line and invokes the saved graph that constructs a line block, validates UTF-8, and normalizes the line ending. The front matter splitter reads only the needed prefix and passes the remaining cursor to the body stage. The body currently collects its lines for the native grammar. See the saved wiring with `formewright --inspect prepare parse`. The Pandoc implementation uses the runtime's kernel substitution. Pandoc also supplies the later HTML and DocBook writers in both pipelines.

```sh
build/formewright markdown-ast tests/fixture/content.md > build/peachpup.xml
build/formewright markdown-ast --reader=pandoc tests/fixture/content.md > build/pandoc.xml
build/formewright publish --reader=peachpup tests/fixture/content.md tests/fixture/layout.xml \
  tests/fixture/style.xml tests/fixture/assets build/native-example
```

The PeachPup reader covers the publication dialect in the fixtures. It handles simple YAML front matter with scalars and flat lists, ATX and Setext headings, paragraphs and line breaks, emphasis, strong text, inline and fenced code, links and standalone figures, block quotes, nested bullet and decimal lists, and pipe tables. Mermaid fences become code blocks with attributes. Use explicit heading IDs for dependable anchors across readers, especially for non-ASCII headings. Pandoc remains available for features such as footnotes, citations, math, advanced YAML, and syntax outside the tested subset.

The differential test decodes each reader's XML with Pandoc 3.10 and compares the resulting ASTs. It also checks the native XML structure, selected parse failures and identical graph views. The publication fixture runs separately with each reader. The native implementation follows the published XML vocabulary. [Pandoc XML format](https://github.com/jgm/pandoc/blob/4377782a9fa61321e8a6ba87dbb75073e01bf3e7/doc/xml.md)

## Inspect the non-XML draft

```sh
build/formewright markdown-draft tests/fixture/content.md
build/formewright --inspect --reader=peachpup prepare parse convert body
```

The native body reader classifies reference definitions by their position in the body line collection. Draft construction and reference indexing can then run independently. The draft is an ordinary PeachPup block with children for headings, paragraphs, lists, code, quotes, and tables. It exposes raw Markdown in named inline fields and table cell slots. The XML stage reads immutable draft fields directly, takes the completed reference index, interprets inline slots, and assigns heading IDs in source order. The `markdown-draft` command reads the draft output directly, before XML rendering. Source lines, headings, paragraphs, and reference definitions specialize ordinary block templates. Front matter follows its own conversion path, using a shared scalar template.

## Agent-created block collections

The asset discovery block emits a block with one named child per SVG path. An ordinary factory specializes an SVG-copy template with the source path for each task. A deterministic agent creates one copy block per path and emits a collection block containing those copy blocks as named children. The execution block submits that collection to PeachPup, which chooses how to schedule its members. Use `formewright --inspect prepare stage-assets batch` to see those stages. The publication includes the realized `asset-copy.mmd` graph when there are assets to copy.

The native Markdown reader allocates a composite for each pipe-table row, including the header. Each row specializes the same template by replacing its stored cell text. The cell conversion graph and XML assembler stay shared. The assembler joins cells in column order. Rows and cells share PeachPup’s scheduler. The blocks read the classified table input and reference definitions, and the result block exposes XML rows in source order.

Front matter has a separate scan, execution, and assembly graph. The scan allocates one block per field and one child per item in each flat list. Workers convert these independent values, then assembly emits entries in key order and list items in source order. Use `formewright --inspect --reader=peachpup prepare parse convert metadata` to inspect the stages.

## Publication inputs

- The Markdown needs a title in its metadata. Give headings and referenced figures stable identifiers. The common fixture exercises emphasis, code, tables, headings, links and figures.
- Keep the layout and style XML in separate versioned files. Layout declares page dimensions and margins in millimeters. A figure contract can specify a placement width, width and height intervals, and an aspect-ratio interval. The publisher checks that the SVG viewBox, the proposed print dimensions and the page's printable area have a feasible intersection at that width. It leaves responsive HTML free to scale an image down on smaller screens.
- The style specifies body font family and size, text color, heading color and link color. Choose one of the supported generic font families shown in the fixture.
- Write source Markdown as UTF-8. Both PDF paths embed a fallback TrueType font for characters outside the base fonts. Set `FORMEWRIGHT_UNICODE_FONT` at configure time to use a font that covers the scripts and symbols in your publication. PDF rendering fails on missing glyphs.

## Publish a fixed-page edition

Use `publish` for either kind of edition. A layout with `mode="fixed"` selects the fixed-page branch, which expects text, layout, and style XML. A layout with `mode="flow"`, or with no mode attribute, selects the Markdown branch. Fixed layouts declare page geometry in points, text placements, and SVG drawing elements. JPEG and PNG artwork under `assets/` is staged with the publication.

```sh
build/formewright --inspect fixed
build/formewright publish --fonts=style/fop.xml \
  content/text.xml layout/layout.xml style/style.xml assets build/fixed-edition
```

The `fixed` branch of the [application graph](../graphs/application.ppgraph) renders SVG pages in HTML and XSL-FO pages in `direct.pdf`. The optional font map reads local FOP `font` and `font-triplet` entries when matching the original edition requires specific fonts. The fixed-page edition has one PDF path. Use the [comparison skill](../skills/formewright-publication-comparison/SKILL.md) to verify it against the original and an earlier Formewright build.
- Refer to SVGs as `assets/filename.svg`. A Mermaid fence needs a unique ID and caption. For example, use `{.mermaid #workflow caption="Publishing workflow"}` on the opening fence. The publisher uses a checked-in `assets/workflow.svg` when present. To render missing diagrams from their source, configure both `FORMEWRIGHT_MERMAID_NODE` and `FORMEWRIGHT_MERMAID_JS` with an installed Node executable and Mermaid CLI entry point. Install Chromium ahead of time and set `PUPPETEER_EXECUTABLE_PATH` when using an existing browser. The fixture's pre-rendered mode has no browser requirement.

## Toolchain and verification

The macOS build used Apple Clang 21, CMake 3.31.12, GNU Make 3.81, Pandoc 3.10, Saxon-HE 12.10, DocBook XSL NS 1.79.2, xsltproc 1.1.45, Apache FOP 2.12, JDK 21.0.4 and Poppler 26.02.0. The generated flowchart test also used Node 24.23.0, Mermaid CLI 12.2.0 and Chrome 149.0.7827.116. CMake finds Pandoc, Java, xsltproc and pdftotext on `PATH`. The Saxon distribution's companion libraries need to remain beside its JAR. Use the FOP distribution directory containing `build/` and `lib/`. The GitHub Actions workflow pins the runtime, Pandoc, Saxon, DocBook stylesheets and FOP, and runs the same fixture headlessly.

The fixture checks the source-to-output semantics, real PDF text, both figure links, generated views, and rejected input for missing references and infeasible ratios. The renderer also fails on reported overflow. The current prototype covers one Markdown file and fixed-aspect SVG figure contracts. Multi-file editions, glossary and index generation, general text/container relationships, full XML schema and XSpec coverage, and visual baselines are still open. The byte sequence of a PDF can vary between builds because FOP writes a wall-clock XMP date and trailer ID. See [FOP-3367](https://issues.apache.org/jira/browse/FOP-3367).
