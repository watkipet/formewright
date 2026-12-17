# Publishing architecture

## Source and build boundary

Content, layout and style are authored independently and committed. The build consumes these inputs without AI or network-dependent creative decisions. Generated intermediates and outputs are not authoritative sources.

```mermaid
flowchart TD
 C[Markdown and assets] --> P[Pandoc XML]
 P --> S[Shared XSLT layers]
 L[Versioned layout] --> S
 T[Versioned style] --> S
 S --> D[DocBook XML]
 S --> F[Direct XSL-FO]
 S --> H[HTML and CSS]
 D --> DF[DocBook XSL-FO]
 DF --> A[PDF A]
 F --> B[PDF B]
 A --> V[Verification]
 B --> V
 H --> V
```

Share normalization, identifiers, semantic enrichment, cross-references and assembly where practical. Exact divergence boundaries emerge during implementation. Use inspectable XML stages and validate changed vocabularies. Both PDF branches target Apache FOP; DocBook uses the latest stable compatible version. HTML may adapt layout to viewport constraints without changing meaning.

## Runtime boundary

The Formewright executable owns the command line and the publication lifecycle. PeachPup’s text codec loads the application hierarchy, contracts, and wiring from the checked-in graph. The project block library supplies native kernels for the graph’s versioned bindings. The shared runtime restores and executes the graph and produces the drill-down views. Agents allocate input-dependent blocks, including the graph of SVG copy tasks, while the application runs. [Build and deployment](peachpup.md)

The saved graph wires composite factories into the Markdown line reader, the YAML metadata scanner, and the SVG copy agent. The reader invokes its factory once per line as it reads. The metadata scanner uses the same scalar factory for top-level scalars and list items. The viewer can inspect these factory definitions and templates before any inputs are read.

Reference classification and draft parsing receive ordinary blocks containing the saved factories for reference definitions, headings, paragraphs, plain list-item text, code, quotes, lists, tables, and columns. Native leaves recognize the syntax and pass the parsed fields to the relevant factory. The number of list items, table cells, and other collection members depends on the input.

The native Markdown reader opens a producer and returns an ordered enumerable. Each advance reads one line and invokes the saved line-construction and normalization graph. The front matter splitter requests only the prefix it needs and passes on the cursor for the rest of the body. A saved conditional sends confirmed front matter to metadata parsing and otherwise preserves the prefix as body input. The body grammar still collects its own ordered lines for reference classification and draft construction, with definitions identified by body line position.

The application graph contains both reflow and fixed-page publication branches. The `publish` command reads the graph's layout-mode output before requesting the matching publication outputs. The fixed branch takes positioned text, page layout, style, and artwork. It validates and assembles them before a shared SVG transformation emits pages for HTML and XSL-FO. PDF production uses the same Apache FOP leaf implementation as the reflow branch, with optional explicit font mappings.

## Proposed publication structure

Separate content/, assets/, layout/, style/ and build output directories. Layout/style XML vocabularies and override precedence remain to be designed. Prefer reusable defaults and explicit overrides. Keep generic transforms separate from publication-specific inputs.

## Build behavior

Use CMake with GNU Make. Report missing references, unsupported directives and unsatisfied constraints. Do not silently discard layout intent. Aim for reproducible outputs with pinned dependencies, fonts and controlled metadata. Byte-for-byte reproducibility must be verified, not assumed.

See [requirements](requirements.md), [contracts](container-contracts.md) and [verification](verification.md).
