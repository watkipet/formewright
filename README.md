# Formewright

**Content. Layout. Style.**

Formewright is an open-source, reproducible publishing system designed for collaboration between human and AI authors. Content, layout and style are independently versioned inputs; publishing is a deterministic, non-agentic build.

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

Design stage. No working publishing engine or installation commands yet. Formewright's own documentation is intended to become a self-hosting test case. PeachPup is an intended early consumer, not a dependency.

## License

[Apache License 2.0](LICENSE).
