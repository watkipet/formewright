# Verification

Use XSpec for independently testable XSLT stages, schema validation for XML vocabularies, and a fixture publication covering supported Markdown, Mermaid, SVG, references, tables, code and layout/style directives.

Compare PDF A and PDF B for normalized text, hierarchy, figures/captions, tables, code whitespace, links and bookmarks. Compare HTML against the same expected semantic content and validate its links and structure. Allow pagination and presentation differences; semantic discrepancies fail the build.

Shared-stage defects can affect every branch identically. Use independent expected-content assertions and source-to-intermediate fixtures. Maintain separate visual regression baselines for each target and review typography and readability.

Test missing references, invalid constraints, unsupported directives, overflow and font availability. Verify reproducibility with pinned dependencies and clean builds. CI should exercise native/headless and containerized builds as practical.

Comparison tools, normalization rules, geometry extraction, tolerances and baseline update policy remain open. No tests have yet been implemented or executed.
