# Dependencies and portability

Use the latest stable mutually compatible versions at implementation time, then record exact tested versions. Do not require Homebrew or containers for native development.

| Dependency | Purpose |
|---|---|
| CMake / GNU Make | Build orchestration |
| Pandoc | Native XML AST |
| Saxon-HE / XSLT 3.0 | Transformation layers |
| DocBook and compatible stylesheets | DocBook PDF branch |
| Apache FOP | XSL-FO rendering |
| XSpec | Transformation tests |
| Mermaid renderer | Diagram generation |
| SVG-capable rendering tools | Illustrations |

Native macOS development should prefer MacPorts. Verify package names, versions, Java runtime, stylesheet compatibility, Mermaid runtime and font availability before publishing install instructions. Support optional container images and headless GitHub Actions CI; pin image and dependency versions and make fonts explicit. Avoid hidden network dependencies during builds.

References: [Pandoc XML](https://github.com/jgm/pandoc/blob/main/doc/xml.md), [DocBook](https://docbook.org/), [FOP](https://xmlgraphics.apache.org/fop/), [MacPorts](https://www.macports.org/).

Exact versions and installation commands are not yet verified.
