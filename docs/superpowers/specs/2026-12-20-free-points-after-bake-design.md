# Drag points after baking, make them free with Option — design

Part 1 of the "Illustrator-like controls" roadmap
(source: Claude Doc "Illustrator-Auswahl- und Bearbeitungslogik – Referenz für Seamly2D", section 14).

## Intent

Yann's workflow: draft block → construct the block with a measurement set → bake measurements → model freely →
send to Illustrator. After baking, points should behave like Illustrator anchors: drag them, and cut them loose from
the construction so the construction points they hung on can be deleted. Open item from the project list:
"Punkte nach dem Backen unabhängig machen und löschen können".

## Decisions taken by Yann (section 14 of the doc)

- Dragging dependent points is only possible after baking the measurements.
- After baking: a normal drag adjusts the tool's own values (length / angle). Dragging with Option (Alt) turns the
  point into a free point.

## Goals

- In a draft block that is baked, dependent points can be dragged and nudged with the arrow keys without the
  "replace formula?" question (there are no formulas left to lose).
- In a block that is not baked, dependent points cannot be dragged or nudged; the status bar says why and how to
  bake. Free points (type `single`) can always be moved, as today.
- Option-drag a dependent point in a baked block: it becomes a free point where it was dropped.
- Right-click "Make Independent" does the same without moving, for the clicked point and all selected points,
  in one undo step.
- A free point keeps its id, name and label position, so children, pattern pieces and groups keep working.
- If the point's tool drew a visible line to the point it hung on, that line stays, as a separate line object.
- A free point that nothing uses can be deleted like any other point. Deleting it must not delete the draft block.
- Construction points that are no longer used after freeing can be deleted.

## Non-goals

- Making curves, arcs or operation results (rotate / move / mirror copies) free.
- Free points for cut tools, curve-axis points and true darts (they create extra curves or two points).
- Snap / overlay / measurement tooltip while dragging a free point (it keeps today's base point dragging).
- A configurable modifier key (Linux question in the doc). Yann works on macOS.

## Anti-goals

- No existing file may load differently. The file format does not change: a free point is a normal `single` point.
- Baking state is never stored in the file; it is derived from the formulas.
- Deleting a free point must never delete the draft block (today deleting a `single` point deletes the whole block).

## Constraints

- "Baked" is decided per draft block: every formula of the active block (point, curve, arc, operation and piece
  formulas, curve control lengths and angles) contains no measurement or variable. `CurrentLength` and
  `CurrentSeamAllowance` are allowed, because baking keeps them.
- macOS modifiers (Qt names): Option = `Qt::AltModifier`, Cmd = `Qt::ControlModifier`.

## Modifier keys while dragging (proposal, waiting for Yann's answer)

| Keys | Today | New |
|---|---|---|
| Option | snap to nearest point | make free |
| Cmd | keep endLine children in place | snap to nearest point |
| Cmd+Option | – | keep endLine children in place |
| Shift | 45° | 45° (unchanged) |

Option-click area selection in the rotate / move / mirror tools is untouched: it only works while such a tool
waits for objects, when point dragging is off.

## Approaches considered

1. **Free point = `single` point with x/y (chosen).** Same type as the block's base point, loads everywhere,
   moves with "arrange draft blocks" (which already moves every `single` point). Needs the delete fix above.
2. **Free point = endLine from the block's base point with numeric length/angle.** No delete fix, but the point
   still depends on the base point and the properties show "length/angle from A" instead of a position.
3. **New point type "free".** Cleanest name, but changes the file format and needs a new tool, dialog and
   schema version. Rejected because of the "nothing may break" rule.

## Left to the builder

- Wording of status bar messages (German translations go into `share/translations/seamly2d_de_DE.ts`).
- Where exactly the bake check is refreshed, as long as it reflects the current document at drag start.
