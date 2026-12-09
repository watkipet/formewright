# Requirements

Status: agreed design baseline; implementation pending.

| ID | Requirement |
|---|---|
| FW-001 | Maintain independently versioned content, layout and style inputs. |
| FW-002 | Support distinct Stylist, Layout Designer and Content Creator roles, human or agentic. |
| FW-003 | Support iterative content/layout negotiation using identified containers with minimum and maximum dimensions. |
| FW-004 | Commit authored content, assets, layout and style; do not regenerate them using AI during publishing. |
| FW-005 | Support Markdown content, Mermaid diagrams and SVG illustrations. |
| FW-006 | Parse Markdown using Pandoc native XML AST. |
| FW-007 | Use layered XSLT 3.0 transformations, sharing stages wherever practical. |
| FW-008 | Produce PDF through DocBook and independently through direct XSL-FO after target-specific divergence. |
| FW-009 | Produce HTML with equivalent semantic content and appropriate layout/style. |
| FW-010 | Validate intermediate XML and references, and report unsatisfied container constraints. |
| FW-011 | Compare output semantics across branches; test shared transformations independently. |
| FW-012 | Support CMake and GNU Make, native MacPorts development, optional containerization and headless CI. |
| FW-013 | Use latest stable compatible dependencies at implementation/update time; pin tested versions for reproducibility. |
| FW-014 | Support stable identifiers, cross-references, glossary/index generation and interface-specific editions. |
| FW-015 | Keep publishing tools independent of consumer projects. |
| FW-016 | Container contracts shall express relationships between dimensions and feasible combinations of sizes, in addition to independent minimum and maximum bounds. |

Proposed implementation details, not fixed requirements: XML layout/style schemas, responsive CSS mechanisms, exact directory layout and negotiation protocol. See [architecture](architecture.md).
