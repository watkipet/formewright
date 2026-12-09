# Formewright

**Content. Layout. Style.**

Formewright is an open-source, reproducible publishing system designed for collaboration between human and AI authors. Content, layout and style are independently versioned inputs. Publishing is a deterministic build.

The intended outputs are HTML and two PDF paths (DocBook and direct XSL-FO), with shared transformations wherever practical and differential verification.

## Design documentation

- [Requirements](docs/requirements.md)
- [Architecture](docs/architecture.md)
- [Agent collaboration](AGENTS.md)
- [Container contracts](docs/container-contracts.md)
- [Verification](docs/verification.md)
- [Dependencies and portability](docs/dependencies.md)
- [Roadmap](docs/roadmap.md)

## Status

The publisher embeds the PeachPup runtime and loads its publishing block library at startup for publishing and inspection commands. It consumes Markdown, separate layout and style XML, SVG assets, and Mermaid diagrams. It produces HTML, a direct XSL-FO PDF, a DocBook PDF, and inspectable intermediate files. The Markdown stage has selectable Pandoc and in-process PeachPup readers with a shared XML AST contract. See the [prototype guide](docs/peachpup.md) for setup, supported syntax, and verification.

## License

[Apache License 2.0](LICENSE).
