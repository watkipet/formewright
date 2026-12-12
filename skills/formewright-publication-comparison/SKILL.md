---
name: formewright-publication-comparison
description: Compare Formewright editions with reference PDFs or an earlier publisher, isolate native Markdown reader differences from renderer or layout differences, and fix publishing regressions.
---

# Compare Formewright publications

- Identify the intended edition, publication sources, required layout mode, baseline files, and candidate build. Keep the original reference and the older publisher output distinct. For a reader comparison run the same Formewright build with the same content, layout, style, and assets through both Markdown readers.
- Compare geometry and extracted text first. Run `python3 scripts/compare_pdfs.py REFERENCE.pdf CANDIDATE.pdf` from this skill directory. The script requires Poppler. It lists pages with changed geometry or text and prints the first text difference per changed page. Use `--fold-ligatures` when the baseline and candidate encode typographic ligatures differently. Test required symbols such as Greek capital delta U+0394 explicitly.
- If the geometry differs for a fixed-layout edition, correct the publication mode or page inputs before tuning visual details. When geometry matches, use `--render` to find pixel differences. Review the changed pages at useful magnification. Inspect figures, text placement, clipping, and fonts. A PDF produced by the old publisher may already have defects, so always compare changed areas with the original reference when available.
- To locate the first regression, compare Markdown ASTs or assembled fixed-page XML, then the relevant HTML or XSL-FO, then the rendered PDF. Leave timestamp differences out of the decision. Repair the shared input, serialized graph, transformation, or renderer that owns the difference and rerun the relevant tests and comparisons.
- Report page counts, dimensions, text and illustration differences, and what was checked visually. Use fixed-page acceptance criteria only when the edition requires fixed layout. Ordinary reflowed HTML and PDFs can differ in pagination while preserving semantics. Keep unpublished manuals and generated proof files local unless asked to publish them.
