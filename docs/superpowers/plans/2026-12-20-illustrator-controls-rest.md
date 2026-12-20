# Illustrator-like Controls, Parts 2–7 — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans. Steps use checkbox (`- [ ]`) syntax.

**Goal:** Finish the draft-mode controls from the Claude Doc "Illustrator-Auswahl- und Bearbeitungslogik" (section 14) on top of part 1 (`2026-12-20-free-points-after-bake.md`), delivered together with part 1 in one macOS build.

**Architecture:** Every part is a small, separate unit with its logic in a testable class and thin wiring in `VMainGraphicsView`, `MainWindow` or the tools. Visual extras (dependency highlight, hover label, smart guides) are overlay items on the draft scene, so no tool's painting changes.

**Tech Stack:** C++ / Qt 6, qmake, QtTest.

**Spec:** Claude Doc section 14 (decisions of 20.12.2026) and `docs/superpowers/specs/2026-12-20-free-points-after-bake-design.md`. Yann asked on 20.12. at 20:22 to plan the rest and build everything in one build by 07:00.

## Global Constraints

- Existing files load unchanged; no file-format change in any part.
- All new behaviour can be used with the mouse; keys follow the scheme of part 7.
- German translations for every new string.
- Nothing may mark the document as modified unless the pattern changed.

## Decisions taken here (my calls, to be checked by Yann)

- **Selection undo** without polluting the undo stack: Cmd+Z first restores the previous selection when the selection changed after the last pattern change; otherwise it undoes as before. Selection changes never mark the file modified.
- **"Whole part" selection** (black arrow) = clicking an object selects every object of the groups it belongs to; objects in no group are selected alone. Direct selection (white arrow) = today's behaviour.
- **Panel instead of dialogs**: the existing "Tool Options" dock already edits formulas live. "Properties" in the right-click menu shows and raises that dock; the old dialog stays reachable as "Properties (Dialog)…". New tools still open their dialog once (the values have to come from somewhere).
- **Curve handles**: a selected spline shows its control points even when "show control points" is off in the preferences. Arcs keep radius/angle (decision in the doc).
- **Key scheme** default is "Illustrator-like", because the fork is built for this way of working; "Seamly2D classic" brings back every old key.

## Review Focus

1. Rubber band direction: a drag that starts right and ends left selects touched items; Shift still adds.
2. Dependency highlight disappears when the selection is cleared and after undo/redo/reparse (no stale overlays pointing to deleted tools).
3. Prefilling a tool from the selection must never feed an object of the wrong kind (a curve into a point slot): wrong kinds are skipped, the tool waits for clicks as before.
4. Selection undo after a reparse (ids may vanish): ids that no longer exist are ignored.
5. Switching the key scheme while a drag is running has no effect until the next drag.

---

### Task 8: Rubber band by direction

**Files:** `src/libs/vwidgets/vmaingraphicsview.{h,cpp}`, new `src/libs/vwidgets/selection_rules.{h,cpp}`, test `tst_selectionrules`.

- Produces: `static Qt::ItemSelectionMode SelectionRules::rubberBandMode(QPoint start, QPoint current)` — `Qt::ContainsItemShape` when `current.x() >= start.x()`, else `Qt::IntersectsItemShape`.
- [ ] Test `rubberBandModeByDirection` (right → Contains, left → Intersects, straight down → Contains). Run, see it fail, implement, run, pass.
- [ ] In `VMainGraphicsView::mouseMoveEvent` while `dragMode() == RubberBandDrag` and the left button is down, call `setRubberBandSelectionMode(rubberBandMode(m_pressPos, event->pos()))`; store `m_pressPos` in `mousePressEvent`.
- [ ] Commit "Rubber band: right encloses, left touches".

### Task 9: Two selection modes

**Files:** new `src/libs/vwidgets/selection_rules.{h,cpp}` (extend), `src/app/seamly2d/mainwindow.{h,cpp,ui}`, `src/libs/vmisc/vcommonsettings.{h,cpp}`.

- Produces: `enum class SelectionMode { Direct, Group };` `static QSet<quint32> SelectionRules::groupMates(const QDomElement &groupsElement, quint32 objectId)` — all `object` ids of every `<group>` that has an `<item object=objectId>` (or `tool=objectId`), the object itself included.
- [ ] Test `groupMatesCollectsAllGroups` (object in two groups → union; object in none → only itself; invisible group still counts).
- [ ] Two checkable actions in the Edit menu and the tool bar: "Select Whole Groups" / "Select Single Objects" (exclusive), remembered in settings (`selection/mode`). In Group mode, `MainWindow` reacts to `draftScene->selectionChanged`: for each newly selected scene object, select all `groupMates` (guard against recursion with a flag).
- [ ] Commit "Select whole groups or single objects".

### Task 10: Show parents and children of the selection

**Files:** new `src/libs/vtools/tools/drawTools/dependency_graph.{h,cpp}`, new `src/libs/vwidgets/dependency_overlay.{h,cpp}`, `mainwindow.cpp`, test `tst_dependencygraph`.

- Produces: `class DependencyGraph { static DependencyGraph build(const QDomElement &calculation); QSet<quint32> parentsOf(quint32 id) const; QSet<quint32> childrenOf(quint32 id) const; }` — direct links only. References are the attributes `basePoint firstPoint secondPoint thirdPoint p1Line p2Line pShoulder center point1 point2 point3 point4 pSpline spline splinePath arc curve curve1 curve2 p1Line1 p2Line1 p1Line2 p2Line2 axisP1 axisP2 tangent crossPoint originPoint` on an element or its children, and `<source><item idObject>` of operations; objects made by an operation (`<destination><item idObject>`) and sub-curves of cut tools map to the element that made them.
- [ ] Tests `endLineParent`, `childrenOfBasePoint`, `operationResultsBelongToOperation`, `numericAttributesAreNotReferences` (a `length="3"` next to an object with id 3 is not a link).
- [ ] `DependencyOverlay` draws a ring around parent points / a halo along parent lines and curves in one colour (blue) and children in another (orange), above all items, not selectable, not in the export. `MainWindow` rebuilds it on `selectionChanged`, hides it when the selection is empty, and clears it before every reparse.
- [ ] Commit "Show parents and children of the selection".

### Task 11: Selection undo

**Files:** new `src/libs/vwidgets/selection_history.{h,cpp}`, `mainwindow.cpp` (undo action), test `tst_selectionhistory`.

- Produces: `class SelectionHistory { void record(const QList<quint32> &ids, int undoIndex); bool canStepBack(int undoIndex) const; QList<quint32> stepBack(); void clear(); }` — keeps up to 50 selections; `canStepBack` is true when the newest entry was recorded at the current undo index (the pattern has not changed since). Also keeps the order in which objects were selected (used by Task 13).
- [ ] Tests `stepsBackWithinSameUndoIndex`, `patternChangeEndsSelectionUndo`, `ignoresDuplicates`.
- [ ] Undo action: if `canStepBack(undoStack->index())` restore that selection (ids that no longer exist are skipped), else normal undo. Never touches the clean state.
- [ ] Commit "Undo selection changes".

### Task 12: Hover label and smart guides

**Files:** new `src/libs/vwidgets/smart_guides.{h,cpp}`, `src/libs/vwidgets/vmaingraphicsscene.cpp`, `vtoolsinglepoint.cpp` (drag), test `tst_smartguides`.

- Produces: `struct GuideHit { bool hasX{false}; bool hasY{false}; qreal x{0}; qreal y{0}; QPointF fromX; QPointF fromY; };` `static GuideHit SmartGuides::align(QPointF target, const QVector<QPointF> &others, qreal tolerance)` — nearest point with |dx| ≤ tolerance gives `x`, nearest with |dy| ≤ tolerance gives `y`.
- [ ] Tests `alignsHorizontally`, `alignsBothAxes`, `nothingOutsideTolerance`.
- [ ] While dragging a point (normal and free), the target snaps to `align` results (tolerance = hit area in scene units) unless Cmd-snap already hit a point; the drag overlay draws thin magenta guide lines to `fromX` / `fromY`.
- [ ] Hover label: in arrow mode, the scene shows a small label next to the cursor with the name of the object under it ("Point A1", "Line A–A3", "Curve A–B", "Arc …"). Uses the item's existing tool tip text first line. Hidden while dragging and outside arrow mode.
- [ ] Commit "Smart guides and hover labels".

### Task 13: Select first, then the tool

**Files:** `mainwindow.cpp` (`SetToolButton` and the tool start functions), test via `SelectionHistory` order (Task 11).

- [ ] When a construction tool is started and points are selected, feed them in the order they were selected: for each id call `dialogTool->ChosenObject(id, SceneObject::Point)` after the dialog and its visualization exist (same effect as clicking). Curves/arcs are fed as `SceneObject::Spline` / `SplinePath` / `Arc` by their scene type. Stop at the first object a dialog rejects (dialog state did not advance). Rotation, move and mirror tools keep their own selection flow (they already take selected objects with ENTER).
- [ ] Clear the scene selection afterwards so the tool's own highlighting shows.
- [ ] Commit "Start a tool with the selected objects".

### Task 14: Panel instead of dialogs

**Files:** `src/libs/vtools/tools/drawTools/vdrawtool.h` (`ContextMenu`), `mainwindow.cpp`.

- [ ] "Properties" in the context menu emits a request that `MainWindow` answers by showing and raising `toolProperties_DockWidget` and selecting the tool in it (`ui->view->itemClicked(tool)`); a new entry "Properties (Dialog)…" opens the old dialog. Same for Enter on a selected object (Illustrator: Enter opens the dialog for the selection → here the panel).
- [ ] Commit "Edit objects in the docked panel".

### Task 15: Curve handles when selected

**Files:** `src/libs/vtools/tools/drawTools/toolcurve/vabstractspline.cpp`, `vtoolspline.cpp`, `vtoolsplinepath.cpp`.

- [ ] On `ItemSelectedChange` a spline shows its control points (and their lines) when selected, and hides them again when deselected unless "show control points" is on. Dragging them keeps today's rules.
- [ ] Commit "Show curve handles of the selected curve".

### Task 16: Key scheme

**Files:** `vcommonsettings.{h,cpp}`, `src/app/seamly2d/dialogs/` preferences page (the one with "use Ctrl to select"), `point_drag.cpp` (`dragMode`), `mainwindow.cpp`.

- Produces: `enum class KeyScheme { Classic, Illustrator };` `VCommonSettings::keyScheme()/setKeyScheme()` (`interface/keyScheme`, default Illustrator). `PointDrag::dragMode(modifiers, scheme)`.
- [ ] Tests in `TST_PointDrag`: Classic = Alt snap, Ctrl keep children, Shift+Alt make free; Illustrator = mapping of part 1.
- [ ] Illustrator scheme also: V = whole groups, A = single objects, Cmd+Shift+A = deselect all, Cmd+A = select all (zoom-to-area moves to Cmd+Alt+A in this scheme only). Classic keeps every current shortcut.
- [ ] Preferences: combo "Key scheme: Seamly2D classic / Illustrator-like".
- [ ] Commit "Switchable key scheme".

### Task 17: Rotation with area selection — find the bug

- [ ] Reproduce with a sample pattern (closed shape, Option-click while the rotation tool waits for objects, Enter, set angle, OK) on the Linux build; compare the selected objects with the objects the rotation dialog received (`DialogRotation::SelectedObject`). Fix the root cause with a test, or report what was checked if it does not reproduce.

### Task 18: One build

- [ ] Run all tests, push, open a pull request into `feat-duplicate-draft-block`, wait for the macOS job, give Yann the download link and the manual check list (part 1 list plus one line per task above).
