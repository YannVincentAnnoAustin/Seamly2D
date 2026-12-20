# Drag Points After Baking, Make Them Free — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** In a baked draft block, dependent points can be dragged and nudged; Option-drag or "Make Independent" turns them into free `single` points that keep their id, so their former parents can be deleted.

**Architecture:** "Baked" is derived from the formulas of the active block (`BakeFormulas::blockIsBaked`), never stored. Freeing a point rewrites its `<point>` element into a `single` element with the same id (plus a separate `<line>` if the old tool drew a visible one) and pushes the block swap through the existing `ReplaceBlockContent` undo command. `BasePointTool` learns the difference between the block origin (first point of the block) and other `single` points, so deleting a free point no longer deletes the block.

**Tech Stack:** C++ / Qt 5 (QtXml DOM, QGraphicsScene), qmake, QtTest (`src/test/Seamly2DTest`).

**Spec:** `docs/superpowers/specs/2026-12-20-free-points-after-bake-design.md`

**Branch:** `claude/project-thread-k74p7p`, based on `feat-duplicate-draft-block`. Pull request into `feat-duplicate-draft-block`; the `pull_request` trigger of `.github/workflows/ci.yml` runs the Linux unit tests and builds `Seamly2D-macos.zip`.

## Global Constraints

- The file format does not change. A free point is `<point type="single" id name x y mx my showPointName/>`; x/y in pattern units, written with `BakeFormulas::number()`.
- Existing files must load unchanged. Nothing about baking is stored in the file.
- Baked = every formula of the active draft block has no name token other than built-in functions (`builInFunctions`, `vmisc/def.h`), `CurrentLength` and `CurrentSeamAllowance`.
- Drag modifiers (Qt names; on macOS Option = `Qt::AltModifier`, Cmd = `Qt::ControlModifier`): Alt alone = make free, Ctrl alone = snap to nearest point, Ctrl+Alt = keep endLine children in place, Shift = 45° (unchanged). **This mapping is a proposal waiting for Yann's answer; it lives in one function (`PointDrag::dragMode`) so a change is one edit.**
- Freeable point types: `endLine alongLine normal bisector shoulder height lineIntersectAxis lineIntersect triangle pointOfContact pointOfIntersectionArcs pointOfIntersectionCircles pointFromCircleAndTangent pointFromArcAndTangent pointOfIntersectionCurves intersectXY`. Never: `single`, `cutArc`, `cutSpline`, `cutSplinePath`, `curveIntersectAxis`, `trueDarts`, operation results.
- Kept line base attribute per type: `endLine`→`basePoint`, `alongLine`→`firstPoint`, `normal`→`firstPoint`, `bisector`→`secondPoint`, `shoulder`→`p1Line`, `height`→`basePoint`, `lineIntersectAxis`→`basePoint`. All other types draw no line. No line is kept when `lineType="none"`.
- User-visible strings are English in code with German translations in `share/translations/seamly2d_de_DE.ts`.
- One undo step per user action.

## Review Focus

1. Undo right after freeing must restore the original element (type, formulas, attributes) and the drawn line exactly; redo frees again. → Task 4 test `undoRestoresOriginal`.
2. A freed point used by a pattern piece and by an endLine child: after the full reparse the piece and the child still resolve (same id). → Task 3 test `keepsIdNameAndLabel` plus manual check in Task 7.
3. Freeing a point that is already `single`, or a point of an excluded type, changes nothing and pushes no undo step. → Task 3 test `refusesExcludedTypes`.
4. Deleting the real block origin still deletes the whole draft block (with the confirmation), deleting a free `single` point deletes only that point and is refused while it has children. → Task 6 tests.
5. Unbaked block: drag, arrow keys, Option-drag and "Make Independent" all do nothing to dependent points and say "bake first"; free points still move. → Task 2 test `mayDragRules` and manual check in Task 7.

---

### Task 1: Detect a baked draft block

**Files:**
- Modify: `src/libs/vtools/undocommands/bake_formulas.h`, `src/libs/vtools/undocommands/bake_formulas.cpp`
- Modify: `src/app/seamly2d/mainwindow.cpp` (`MainWindow::bakeMeasurements`, use the moved field collection)
- Create: `src/test/Seamly2DTest/tst_bakedetect.h`, `src/test/Seamly2DTest/tst_bakedetect.cpp`
- Modify: `src/test/Seamly2DTest/Seamly2DTest.pro`, `src/test/Seamly2DTest/qttestmainlambda.cpp`

**Interfaces:**
- Produces:
  - `static bool BakeFormulas::isBaked(const QString &formula)` — true for an empty formula, a number, or a formula whose name tokens are only built-in functions, `CurrentLength`, `CurrentSeamAllowance`. False if the formula does not parse.
  - `static QVector<VFormulaField> BakeFormulas::collectFields(const VAbstractPattern *doc)` — `doc->ListExpressions()` plus `angle1 angle2 length1 length2` of every `spline` and `pathPoint` element (the code now inline in `MainWindow::bakeMeasurements`).
  - `static QString BakeFormulas::blockOf(const QDomElement &element)` — name of the enclosing `draftBlock`, empty if none (moved from the lambda in `bakeMeasurements`).
  - `static bool BakeFormulas::blockIsBaked(const VAbstractPattern *doc, const QString &blockName)` — every field of `collectFields` whose `blockOf` is `blockName` is `isBaked`.

- [ ] **Step 1: Write the failing test** `TST_BakeDetect::isBakedCases` (data-driven):

```cpp
QTest::newRow("number")         << "12.5"                     << true;
QTest::newRow("empty")          << ""                         << true;
QTest::newRow("arithmetic")     << "(3+4)*2"                  << true;
QTest::newRow("function")       << "sqrt(16)+sin(1)"          << true;
QTest::newRow("negative")       << "-5"                       << true;
QTest::newRow("currentLength")  << "CurrentLength/2"          << true;
QTest::newRow("seamAllowance")  << "CurrentSeamAllowance*2"   << true;
QTest::newRow("measurement")    << "bust_arc_f/2"             << false;
QTest::newRow("line variable")  << "Line_A_A1+1"              << false;
QTest::newRow("increment")      << "#ease"                    << false;
QTest::newRow("broken")         << "3+*"                      << false;
// QCOMPARE(BakeFormulas::isBaked(formula), expected);
```

- [ ] **Step 2: Run it to make sure it fails** — `qmake Seamly2D.pro && make -j$(nproc) && xvfb-run -a make check` (from a build dir). Expected: compile error, `isBaked` is not a member of `BakeFormulas`.

- [ ] **Step 3: Implement `isBaked`** — parse with `qmu::QmuTokenParser(formula, false, false)` (as `BakeFormulas::bake` does), catch `qmu::QmuParserError` → false; a token is a name if its first character is a letter, `_` or `#`; every name must be in `builInFunctions` or equal `currentLength` / `currentSeamAllowance`.

- [ ] **Step 4: Move the field collection** into `collectFields` / `blockOf`, add `blockIsBaked`, and make `MainWindow::bakeMeasurements` call `collectFields` and `blockOf` instead of its local code. Behaviour of the bake dialog must not change.

- [ ] **Step 5: Run the tests** — `xvfb-run -a make check`. Expected: `TST_BakeDetect` passes, all earlier tests pass.

- [ ] **Step 6: Commit** — `git commit -m "Tell whether a draft block is baked"` (only the files above).

---

### Task 2: Drag only after baking, new modifier keys

**Files:**
- Modify: `src/libs/vtools/tools/drawTools/toolpoint/point_drag.h`, `point_drag.cpp`
- Modify: `src/libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/vtoolsinglepoint.h`, `vtoolsinglepoint.cpp` (`startDrag`, `updateDrag`, `finishDrag`, `nudge`)
- Modify: `src/test/Seamly2DTest/tst_pointdrag.h`, `tst_pointdrag.cpp`

**Interfaces:**
- Consumes: `BakeFormulas::blockIsBaked(doc, doc->getActiveDraftBlockName())` (Task 1).
- Produces:
  - `struct DragMode { bool makeFree{false}; bool snap{false}; bool keepChildren{false}; bool snap45{false}; };`
  - `static DragMode PointDrag::dragMode(Qt::KeyboardModifiers modifiers)` — the mapping from Global Constraints. `snap45` = Shift.
  - `static bool PointDrag::mayDrag(const QString &toolType, bool blockBaked)` — `single` always true; other types need `canDrag(toolType) && blockBaked`.
  - `static QString PointDrag::bakeFirstMessage()` — "Bake the measurements first (Tools > Bake Measurements…). Then dependent points can be dragged."

- [ ] **Step 1: Write the failing tests** in `TST_PointDrag`:
  - `dragModeMapping`: `dragMode(Qt::AltModifier)` → `makeFree` only; `dragMode(Qt::ControlModifier)` → `snap` only; `dragMode(Qt::ControlModifier | Qt::AltModifier)` → `keepChildren` only; `dragMode(Qt::ShiftModifier)` → `snap45` only; `dragMode(Qt::NoModifier)` → all false.
  - `mayDragRules`: `mayDrag("single", false)` true; `mayDrag("endLine", false)` false; `mayDrag("endLine", true)` true; `mayDrag("trueDarts", true)` false.

- [ ] **Step 2: Run them to make sure they fail** — `xvfb-run -a make check`. Expected: compile error, `dragMode` / `mayDrag` missing.

- [ ] **Step 3: Implement `dragMode`, `mayDrag`, `bakeFirstMessage`** in `point_drag.cpp`.

- [ ] **Step 4: Wire them into `VToolSinglePoint`:**
  - `startDrag()`: if `!mayDrag(type, blockIsBaked(...))` → show `bakeFirstMessage()` in the status bar (`qApp->getMainWindow()->statusBar()` or the existing `setStatusMessage` route), return false (forbidden cursor, as today for undraggable types). Base point (`single`) path unchanged.
  - `updateDrag()` / `finishDrag()`: use `dragMode(modifiers)`; `snap` replaces the old Alt check, `keepChildren` replaces the old Ctrl check. `makeFree` is wired in Task 4; until then treat it like a normal drag.
  - Remove both `askReplaceFormula` calls (`finishDrag`, `nudge`); formulas without variables are replaced silently. Keep `askReplaceFormula` itself only if something else still calls it, otherwise delete it and its declaration.
  - `nudge()`: skip points where `mayDrag` is false; if that skipped every point, show `bakeFirstMessage()`.

- [ ] **Step 5: Run the tests** — `xvfb-run -a make check`. Expected: all pass.

- [ ] **Step 6: Commit** — `git commit -m "Drag dependent points only in baked blocks; Cmd snaps"`.

---

### Task 3: Rewrite a point into a free point (pattern file only)

**Files:**
- Create: `src/libs/vtools/tools/drawTools/toolpoint/free_point.h`, `free_point.cpp`
- Modify: `src/libs/vtools/tools/tools.pri`
- Create: `src/test/Seamly2DTest/tst_freepoint.h`, `tst_freepoint.cpp`; register in `Seamly2DTest.pro` and `qttestmainlambda.cpp`

**Interfaces:**
- Produces (class `FreePoint`, `Q_DECLARE_TR_FUNCTIONS(FreePoint)`):
  - `static bool canFree(const QString &toolType)` — the freeable list from Global Constraints.
  - `static QString lineBaseAttribute(const QString &toolType)` — the table from Global Constraints, empty if none.
  - `static bool rewrite(QDomElement &calculation, quint32 pointId, QPointF positionInUnits, const std::function<quint32()> &nextId)` — inside a (cloned) `<calculation>` element: replaces the `<point id=pointId>` with a `single` element carrying the same `id name mx my showPointName` and `x y` = position (via `BakeFormulas::number`). If `lineBaseAttribute` is non-empty and `lineType` is not `none`, inserts right after it `<line id=nextId() firstPoint=<base> secondPoint=pointId lineType lineWeight lineColor/>` copied from the old element. Returns false and changes nothing if the point is missing or `!canFree(type)`.

- [ ] **Step 1: Write the failing tests** with an inline pattern like `tst_splinetocurve.cpp` (points A `single` id 1, B `single` id 2, C `endLine` id 3 on A with `lineType="solidLine" lineWeight="0.35" lineColor="black" length="10" angle="90"`, D `alongLine` id 4 on A–B with `lineType="none"`, E `endLine` id 5 on C, F `cutSpline` id 7):
  - `keepsIdNameAndLabel`: after `rewrite(calc, 3, {4.5, 7.25}, ...)` element id 3 has `type="single"`, `name="C"`, same `mx my showPointName`, `x="4.5" y="7.25"`, no `basePoint length angle lineType` attributes; E still has `basePoint="3"`.
  - `keepsVisibleLine`: same rewrite with `nextId` returning 100 → the next sibling is `<line id="100" firstPoint="1" secondPoint="3" lineType="solidLine" lineWeight="0.35" lineColor="black"/>`.
  - `noLineWhenInvisible`: `rewrite(calc, 4, ...)` adds no `<line>`; `nextId` is never called.
  - `refusesExcludedTypes`: `rewrite` on id 1 (`single`), id 7 (`cutSpline`) and id 99 (missing) returns false and the calculation is unchanged (compare `toString()` before/after).

- [ ] **Step 2: Run them to make sure they fail** — `xvfb-run -a make check`. Expected: compile error, `free_point.h` missing.

- [ ] **Step 3: Implement `FreePoint::canFree`, `lineBaseAttribute`, `rewrite`.**

- [ ] **Step 4: Run the tests** — `xvfb-run -a make check`. Expected: all pass.

- [ ] **Step 5: Commit** — `git commit -m "Rewrite a constructed point into a free point"`.

---

### Task 4: Free points with Option-drag, one undo step

**Files:**
- Modify: `src/libs/vtools/tools/drawTools/toolpoint/free_point.h`, `free_point.cpp`
- Modify: `src/libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/vtoolsinglepoint.cpp` (`updateDrag`, `finishDrag`)
- Modify: `src/test/Seamly2DTest/tst_freepoint.h`, `tst_freepoint.cpp`

**Interfaces:**
- Consumes: `FreePoint::rewrite` (Task 3), `PointDrag::dragMode` (Task 2), `ReplaceBlockContent` / `DraftBlockSwap` (`src/libs/vtools/undocommands/replace_block_content.h`).
- Produces:
  - `struct FreePointRequest { quint32 id; QPointF positionInUnits; };`
  - `static QVector<DraftBlockSwap> FreePoint::swaps(const QDomElement &draftBlock, const QVector<FreePointRequest> &requests, const std::function<quint32()> &nextId)` — clones the block, rewrites every request, returns one swap (empty vector if nothing was rewritten).
  - `static bool FreePoint::run(VAbstractPattern *doc, const QVector<FreePointRequest> &requests)` — finds the active block element, builds `swaps` with `VContainer::getNextId` as `nextId`, pushes `ReplaceBlockContent(doc, swaps, tr("make point independent"))` connected to `VAbstractPattern::NeedFullParsing`. Returns false (no undo step) if `swaps` is empty.

- [ ] **Step 1: Write the failing test** `undoRestoresOriginal`: build `swaps` for id 3 on the Task 3 pattern; `before` equals the original block (`toString()`), `after` contains the `single` element and the `<line>`. Applying `before` back gives the original text exactly.

- [ ] **Step 2: Run it to make sure it fails** — `xvfb-run -a make check`. Expected: compile error, `FreePoint::swaps` missing.

- [ ] **Step 3: Implement `swaps` and `run`.**

- [ ] **Step 4: Wire Option-drag:**
  - `startDrag()`: allow types with `FreePoint::canFree` even when `PointDrag::canDrag` is false (e.g. `lineIntersect`), still only in a baked block.
  - `updateDrag()` with `makeFree`: the point lands on the target itself (Shift = 45° around the drag start); overlay anchor = drag start, text "Free point · Δx %1 · Δy %2".
  - `finishDrag()` with `makeFree`: run `FreePoint::run(doc, {{m_id, target in pattern units}})` through `QTimer::singleShot(0, …)` (the reparse deletes this tool, same pattern as "Convert to Curve…" in `VDrawTool::ContextMenu`).

- [ ] **Step 5: Run the tests** — `xvfb-run -a make check`. Expected: all pass.

- [ ] **Step 6: Commit** — `git commit -m "Option-drag makes a point independent"`.

---

### Task 5: "Make Independent" in the right-click menu

**Files:**
- Modify: `src/libs/vtools/tools/drawTools/vdrawtool.h` (`VDrawTool::ContextMenu`)

**Interfaces:**
- Consumes: `FreePoint::canFree`, `FreePoint::run` (Tasks 3–4), `BakeFormulas::blockIsBaked` (Task 1).

- [ ] **Step 1: Add the action** next to "Convert to Curve…": shown when the clicked element is a `<point>` with `FreePoint::canFree(type)`. In an unbaked block it is disabled and reads "Make Independent (bake measurements first)". Triggered: collect the clicked point plus every selected scene item that is a `VToolSinglePoint` with a freeable type, each at its current position (`VPointF` from the tool's data, converted with `qApp->fromPixel`), and call `FreePoint::run` once via `QTimer::singleShot(0, …)`.

- [ ] **Step 2: Build and run the tests** — `make -j$(nproc) && xvfb-run -a make check`. Expected: builds, all pass. (Menu behaviour is checked by hand in Task 7.)

- [ ] **Step 3: Commit** — `git commit -m "Right-click: make points independent"`.

---

### Task 6: Free `single` points delete like normal points

**Files:**
- Modify: `src/libs/vtools/tools/drawTools/toolpoint/toolsinglepoint/basepoint_tool.h`, `basepoint_tool.cpp` (`deleteTool`, `showContextMenu`)
- Create: `src/test/Seamly2DTest/tst_basepointorigin.h`, `tst_basepointorigin.cpp`; register them

**Interfaces:**
- Produces: `static bool BasePointTool::isBlockOrigin(const QDomElement &point)` — true if `point` is the first element child of its `<calculation>`.

- [ ] **Step 1: Write the failing test** `TST_BasePointOrigin::originIsFirstPoint`: in a calculation with `single` id 1, `endLine` id 2, `single` id 3 → `isBlockOrigin(id 1)` true, `isBlockOrigin(id 3)` false.

- [ ] **Step 2: Run it to make sure it fails** — `xvfb-run -a make check`. Expected: compile error.

- [ ] **Step 3: Implement** `isBlockOrigin`; in `deleteTool` call `VAbstractTool::deleteTool(ask)` when the point is not the origin (refused while it has children, as for every point); in `showContextMenu` use `ContextMenu<BasePointDialog>(event, id)` (default remove option, references followed) for non-origin points. The origin keeps today's behaviour.

- [ ] **Step 4: Run the tests** — `xvfb-run -a make check`. Expected: all pass.

- [ ] **Step 5: Commit** — `git commit -m "Delete free points without deleting the draft block"`.

---

### Task 7: German texts, manual check, macOS build

**Files:**
- Modify: `share/translations/seamly2d_de_DE.ts`

- [ ] **Step 1: Add German translations** for every new string (Tasks 2, 4, 5), e.g. "Make Independent" → "Unabhängig machen", "Free point" → "Freier Punkt", "make point independent" → "Punkt unabhängig machen", the bake-first message → "Erst die Maße backen (Werkzeuge > Maße backen…). Dann lassen sich abhängige Punkte ziehen."

- [ ] **Step 2: Push and open the pull request** into `feat-duplicate-draft-block`; wait for CI. Expected: "Linux: Run unit tests" green, `Seamly2D-macos.zip` artifact present.

- [ ] **Step 3: Manual check on the Mac build** (list goes into the PR description for Yann):
  1. Open an existing pattern: looks identical.
  2. Unbaked block: dragging / arrow keys on a dependent point do nothing and show the bake hint; base point still drags.
  3. Bake, drag an endLine point: length/angle change, no question asked. Cmd-drag snaps, Cmd+Option keeps children.
  4. Option-drag a point that a piece uses: it becomes free, piece still fine, its visible line is still there.
  5. Former parent point now deletable; undo brings everything back in one step.
  6. Right-click "Unabhängig machen" on three selected points: one undo step.
  7. Delete a free point: only that point goes. Delete the block's first point: block deletion question as before.
  8. Save, reopen: same result.

- [ ] **Step 4: Commit** — `git commit -m "German texts for independent points"`.
