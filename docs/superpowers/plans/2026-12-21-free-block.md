# Baking Frees the Whole Block (Part 1) — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** After baking, a draft block consists only of free objects: `single` points, plain lines, splines and arcs with numeric values, and standalone copies instead of operation results.

**Architecture:** One pure DOM rewriter, `FreeBlock`, turns a cloned `<calculation>` element into its free form. It reads positions and curve data through a small `BlockGeometry` interface, so tests use a fake and the app uses an adapter over `VContainer`. The result is pushed as one `ReplaceBlockContent` undo command, the same way `FreePoint` does today.

**Tech Stack:** C++ / Qt 6, qmake, QtTest (`src/test/Seamly2DTest`).

**Spec:** `docs/superpowers/specs/2026-12-21-macro-bake-model-design.md`, section "2. Backen = alles frei". Builds on `docs/superpowers/specs/2026-12-20-free-points-after-bake-design.md` (`FreePoint`, `BakeFormulas`, `ReplaceBlockContent`).

## Global Constraints

- No file-format change. Only existing element types: `point type="single"`, `line`, `spline` (`simpleInteractive`, `pathInteractive`, `cubicBezier`, `cubicBezierPath`), `arc`, `elArc`.
- Every object keeps its id, name, label offsets, colour, pen style and line weight. Pieces, groups and `modeling` nodes keep working without being touched.
- Geometry must not move: every object is at the same place before and after (tolerance 0.001 mm).
- One undo step for the whole operation.
- Existing files load unchanged; nothing is rewritten on load.
- German translation for every new string (`share/translations/seamly2d_de_DE.ts`).
- Nothing marks the document as modified unless the block changed.

## Review Focus

1. A block that is already free: running again changes nothing, pushes no undo command and does not mark the file modified.
2. Objects of another block referenced from this block (and the other way round) keep resolving after the rewrite.
3. A cut tool whose two curve segments are used by a piece path or another tool: both segments still exist with the same ids afterwards.
4. An operation (rotate / mirror / move) on a curve whose end points are not part of the operation: the copy gets new end points with unique, valid names.
5. A formula that cannot be evaluated: the block is left untouched and the user gets a message naming the object.

---

### Task 1: `BlockGeometry` and freeing every point tool

**Files:**
- Create: `src/libs/vtools/tools/drawTools/free_block.h`, `free_block.cpp` (add to `src/libs/vtools/tools/tools.pri`)
- Test: `src/test/Seamly2DTest/tst_freeblock.h`, `tst_freeblock.cpp` (add to `Seamly2DTest.pro` and `qttestmainlambda.cpp`)

**Interfaces:**
- Consumes: `FreePoint::lineBaseAttributes(const QString&)`, `BakeFormulas::number(qreal)`.
- Produces:

```cpp
struct FreeNode   { quint32 pointId{0}; QPointF pos; qreal angle1{0}, angle2{0}, length1{0}, length2{0}; }; // units, degrees
struct FreeCurve  { QVector<FreeNode> nodes; };                 // 2 nodes = simple spline, more = spline path
struct FreeArc    { quint32 centerId{0}; QPointF center; qreal radius1{0}, radius2{0}, f1{0}, f2{0}, rotation{0}; bool elliptical{false}; };

class BlockGeometry
{
public:
    virtual ~BlockGeometry() = default;
    virtual bool point(quint32 id, QPointF &posInUnits) const = 0;
    virtual bool curve(quint32 id, FreeCurve &curve) const = 0;
    virtual bool arc(quint32 id, FreeArc &arc) const = 0;
    virtual bool evaluate(const QDomElement &element, const QString &formula, QString &number) const = 0;
    virtual QString newPointName() const = 0;   // unique on every call
};

class FreeBlock
{
    Q_DECLARE_TR_FUNCTIONS(FreeBlock)
public:
    struct Result { bool changed{false}; QString error; };
    /** Rewrites @p calculation in place. @p used = ids referenced anywhere in the document outside their own element. */
    static Result rewrite(QDomElement &calculation, const BlockGeometry &geometry, const QSet<quint32> &used,
                          const std::function<quint32()> &nextId);
    static bool isFree(const QDomElement &calculation);
    static QSet<quint32> referencedIds(const QDomElement &patternRoot);
};
```

- [ ] **Step 1: Failing tests** in `tst_freeblock.cpp`, with a `FakeGeometry` backed by `QHash`es. Fixture: the pattern of `tst_freepoint.cpp` plus `curveIntersectAxis`, `trueDarts` (`point1`/`point2`, `name1`/`name2`, `mx1`…), `cutSplinePath`, `cutArc`.
  - `pointsBecomeSingle`: every `point` element afterwards has `type="single"`, the id/name/mx/my/showPointName of before and `x`/`y` from the fake.
  - `visibleLinesStay`: an `endLine` with `lineType="solidLine"` leaves a `line` from `basePoint` to the point with the same `lineType`, `lineWeight`, `lineColor`; `lineType="none"` leaves none.
  - `trueDartsBecomeTwoPoints`: two `single` points with ids `point1`, `point2` and names `name1`, `name2`.
  - `cutSegmentsKeptWhenUsed`: with the two segment ids in `used`, two `spline` elements with those ids exist; with empty `used`, none.
  - `orderKept`: the freed point is at the DOM position of the old tool (children parse after their parents).
  - `alreadyFreeChangesNothing`: second call returns `changed == false` and the DOM text is identical.
- [ ] **Step 2:** Run `Seamly2DTest tst_FreeBlock`; expect link/compile failure.
- [ ] **Step 3:** Implement. Segment ids of cut tools: read how `VToolCutSpline::Create`, `VToolCutSplinePath::Create`, `VToolCutArc::Create` assign them when parsing and mirror that rule in one helper `cutSegmentIds(const QDomElement&)`; pin the rule with a test.
- [ ] **Step 4:** Run the tests; expect PASS.
- [ ] **Step 5:** Commit.

### Task 2: Curves and arcs carry numbers only

**Files:** Modify `free_block.cpp`; Test `tst_freeblock.cpp`.

**Interfaces:** Consumes `BlockGeometry::evaluate`. Produces nothing new.

- [ ] **Step 1: Failing tests**
  - `splineFormulasBecomeNumbers`: `simpleInteractive` with `length1="Line_A_B/3"` gets the fake's number; `pathInteractive` children `pathPoint` likewise (`angle1`, `angle2`, `length1`, `length2`).
  - `arcFormulasBecomeNumbers`: `arc` `simple` and `arcWithLength`, `elArc`: `radius`, `radius1`, `radius2`, `angle1`, `angle2`, `length`, `rotationAngle`.
  - `unevaluableFormulaAborts`: fake returns false for one formula → `Result.error` names the object, DOM text identical to before.
- [ ] **Step 2:** Run; expect FAIL.
- [ ] **Step 3:** Implement; evaluate on a scratch clone and swap in only on success.
- [ ] **Step 4:** Run; expect PASS.
- [ ] **Step 5:** Commit.

### Task 3: Operation results become standalone objects

**Files:** Modify `free_block.cpp`; Test `tst_freeblock.cpp`.

**Interfaces:** Consumes `BlockGeometry::point/curve/arc/newPointName`.

- [ ] **Step 1: Failing tests** (fixture: `operation type="rotation"` with `<source>` items point 1, point 2, spline 6 and `<destination>` items 20, 21, 22; a second operation `moving` on spline 6 only, destination 30; a `mirrorByLine` on an arc, destination 40)
  - `operationRemoved`: no `operation` element is left.
  - `destinationPointsBecomeSingle`: ids 20, 21 are `single` points; names come from the destination's suffix rule already used by the tool (source name + `suffix` attribute); `mx`/`my` from the destination item.
  - `destinationCurveReusesDestinationPoints`: spline 22 is `simpleInteractive` with `point1="20"`, `point4="21"` and the fake's angles/lengths.
  - `missingEndPointsAreCreated`: spline 30 references two new `single` points with ids from `nextId` and names from `newPointName()`, inserted before the spline.
  - `arcCopyGetsCenter`: arc 40 has a new centre point and numeric radius/angles; mirrored arcs keep their direction as stored by the fake.
  - `visibilityAndStyleKept`: colour / pen style / line weight of the source object are copied to the copy.
- [ ] **Step 2:** Run; expect FAIL.
- [ ] **Step 3:** Implement. A destination end point "exists" when the curve's source end point id is among the operation's source items; map through the item order.
- [ ] **Step 4:** Run; expect PASS.
- [ ] **Step 5:** Commit.

### Task 4: `VContainer` adapter, command and round-trip proof

**Files:**
- Create: `src/libs/vtools/tools/drawTools/container_geometry.h/.cpp` (`class ContainerGeometry : public BlockGeometry`, constructed from `const VContainer*`, `VAbstractPattern*`)
- Modify: `free_block.h/.cpp` — `static bool run(VAbstractPattern *doc, const VContainer *data, const QString &blockName, QString *error = nullptr);`
- Test: `src/test/Seamly2DTest/tst_freeblockroundtrip.h/.cpp`, fixtures in `src/test/Seamly2DTest/share/freeblock/`

- [ ] **Step 1: Failing test** `roundTripKeepsGeometry` (data-driven over fixture files; one must contain every tool type the parser knows, see the type lists in `VPattern::ParsePointElement`, `ParseSplineElement`, `ParseArcElement`, `ParseOperationElement`; one has two blocks referencing each other; one has pieces using cut segments): parse, record for every object id its points / curve polyline (`GetPoints()`), free each block, full parse again without errors, compare per id within 0.001 mm; `FreeBlock::isFree` is true for every block; pieces' `MainPathPoints` are unchanged.
- [ ] **Step 2:** Run; expect FAIL.
- [ ] **Step 3:** Implement the adapter and `run` (clone block → `rewrite` → `ReplaceBlockContent(doc, swaps, tr("make block free"))`, connect `NeedFullParsing`).
- [ ] **Step 4:** Run; expect PASS. Also run the whole `Seamly2DTest` once.
- [ ] **Step 5:** Commit.

### Task 5: Wiring into "Bake Measurements"

**Files:** Modify `src/app/seamly2d/mainwindow.cpp/.h/.ui`, `src/libs/vtools/tools/drawTools/toolpoint/point_drag.cpp` only if it needs the new check, `share/translations/seamly2d_de_DE.ts`.

**Interfaces:** Consumes `FreeBlock::run`, `FreeBlock::isFree`, `BakeFormulas`.

- [ ] **Step 1:** In `MainWindow::bakeMeasurements` add a checkbox "Make everything independent" (German: „Alles unabhängig machen“), checked by default, stored in settings. When checked: bake and free run inside one `undoStack->beginMacro(tr("bake and free"))`, for the active block or all blocks as chosen in the dialog.
- [ ] **Step 2:** New action "Make Block Independent" (German: „Block unabhängig machen“) in the same menu, enabled in draft mode when the active block is not free; it runs `FreeBlock::run` on the active block.
- [ ] **Step 3:** On error show the message from `FreeBlock` and change nothing.
- [ ] **Step 4:** Manual check under `xvfb`: open a fixture, bake with the checkbox, save, reopen, undo/redo once; `git diff` of an untouched reopened file is empty.
- [ ] **Step 5:** Commit.
