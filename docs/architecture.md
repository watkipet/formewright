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

The Formewright executable owns the command line and the publication lifecycle. It uses the embedded PeachPup interface to load the project block library. Markdown readers, publication graphs, and native publishing kernels live in that library. The shared runtime executes the graph and produces its drill-down views. [Build and deployment](peachpup.md)

## Proposed publication structure

Separate content/, assets/, layout/, style/ and build output directories. Layout/style XML vocabularies and override precedence remain to be designed. Prefer reusable defaults and explicit overrides. Keep generic transforms separate from publication-specific inputs.

## Build behavior

Use CMake with GNU Make. Report missing references, unsupported directives and unsatisfied constraints. Do not silently discard layout intent. Aim for reproducible outputs with pinned dependencies, fonts and controlled metadata. Byte-for-byte reproducibility must be verified, not assumed.

See [requirements](requirements.md), [contracts](container-contracts.md) and [verification](verification.md).
