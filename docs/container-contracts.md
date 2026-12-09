# Container contracts

A container is the interface between the Layout Designer and Content Creator. Layout needs identities and size bounds, not internal content; content needs those bounds, not page placement. Style specifications affect both.

## Negotiation loop

1. Content Creator identifies semantic units and their feasible size needs.
2. Layout Designer proposes containers and minimum/maximum dimensions.
3. Content Creator checks feasibility under the agreed style and requests changes if necessary.
4. Both revise until compatible, then commit their respective source documents and agreed constraints.
5. Build validates actual rendered geometry where measurable; failures return to authoring, not automatic content rewriting.

## Illustrative contract (not a finalized schema)

```xml
<container id="tutorial-figure">
  <width min="80mm" max="120mm"/>
  <height min="50mm" max="90mm"/>
</container>
```

Stable IDs, units, min/max bounds, target-specific constraints, overflow behavior, pagination/splitting, responsive viewport ranges and measurement tolerances need explicit design. Text height depends on width, fonts and rendering; independent bounds alone may be insufficient. Consider feasible width/height relationships and renderer feedback.

Open questions: ownership of shared contract files, conflict resolution, negotiation termination, and how to measure actual geometry in each renderer. No protocol or schema has been implemented.
