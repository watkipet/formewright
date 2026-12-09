# Agent collaboration

Read the README and design documents before changing the project. Distinguish agreed requirements from proposed implementation details. Record unresolved questions and disclose validation failures.

## Authoring roles

- Stylist owns versioned visual specifications: fonts, colors, typography and appearance. Communicate changes that affect measured geometry.
- Layout Designer owns versioned composition and container geometry; coordinate chapters, headings, sections, figures and other content units with the Content Creator.
- Content Creator owns versioned Markdown, Mermaid, SVG and other authored assets. Preserve semantic meaning and stable identifiers.

Content Creator and Layout Designer negotiate container identities and minimum/maximum sizes iteratively. Neither needs to dictate the other's internal implementation. Record agreed contracts and revise them together when necessary. See [container contracts](docs/container-contracts.md).

Humans may perform any role. Keep role-specific changes reviewable; coordinate changes that cross ownership boundaries. Never silently truncate, rewrite or resize content beyond agreed constraints.

## Engineering work

Keep generic publishing code independent of individual publications. Use CMake and GNU Make; support native and containerized headless builds. Keep intermediate XML inspectable and test transformation layers. Do not require AI during publishing. Do not manually edit generated outputs. Do not claim tests passed unless executed. Record exact tested dependency versions and update documentation when decisions change.
