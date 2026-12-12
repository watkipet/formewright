# Dependencies and portability

Use the latest stable mutually compatible versions at implementation time, then record exact tested versions. Do not require Homebrew or containers for native development.

| Dependency | Purpose |
|---|---|
| CMake / GNU Make | Build orchestration |
| Pandoc | Native XML AST |
| Saxon-HE / XSLT 3.0 | Transformation layers |
| DocBook and compatible stylesheets | DocBook PDF branch |
| Apache FOP | XSL-FO rendering |
| Unicode TrueType font | Embedded PDF fallback for characters outside the base fonts |
| XSpec | Transformation tests |
| Mermaid renderer | Diagram generation |
| SVG-capable rendering tools | Illustrations |

Native macOS development should prefer MacPorts. Verify package names, versions, Java runtime, stylesheet compatibility, Mermaid runtime and font availability before publishing install instructions. Support optional container images and headless GitHub Actions CI; pin image and dependency versions and make fonts explicit. Avoid hidden network dependencies during builds.

Formewright looks for DejaVu Sans or a system Arial TrueType font. Set `FORMEWRIGHT_UNICODE_FONT` to the path of a TrueType font with the character coverage your publication needs. GitHub Actions installs DejaVu Sans.

References: [Pandoc XML](https://github.com/jgm/pandoc/blob/main/doc/xml.md), [DocBook](https://docbook.org/), [FOP](https://xmlgraphics.apache.org/fop/), [MacPorts](https://www.macports.org/).

Exact versions and installation commands are not yet verified.
