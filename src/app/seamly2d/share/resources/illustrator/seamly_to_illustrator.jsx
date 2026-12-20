// Seamly2D: place draft blocks on new artboards in an Adobe Illustrator document.
// Seamly2D writes the configuration into the line below before it runs this script.
// The document is left open and is NOT saved.
var SEAMLY_CONFIG = /*@CONFIG@*/null;

(function (cfg) {
    if (!cfg) {
        return "ERR:no configuration";
    }

    var oldCoordinates = app.coordinateSystem;
    var oldInteraction = app.userInteractionLevel;

    function findOpenDocument(path) {
        var wanted = new File(path);
        for (var i = 0; i < app.documents.length; i++) {
            try {
                if (app.documents[i].fullName.fsName === wanted.fsName) {
                    return app.documents[i];
                }
            } catch (e) {
                // Unsaved documents have no file name.
            }
        }
        return null;
    }

    function layerNamed(doc, name) {
        for (var i = 0; i < doc.layers.length; i++) {
            if (doc.layers[i].name === name) {
                return doc.layers[i];
            }
        }
        var layer = doc.layers.add();
        layer.name = name;
        return layer;
    }

    function importSvg(layer, file) {
        try {
            return layer.groupItems.createFromFile(file);
        } catch (e) {
            // Older versions: place the file and embed it, which turns it into vectors.
            var placed = layer.placedItems.add();
            placed.file = file;
            placed.embed();
            return layer.pageItems[0];
        }
    }

    // The invisible frame Seamly2D puts into every SVG, searched in nested groups.
    function findFrame(container) {
        for (var i = 0; i < container.pageItems.length; i++) {
            var item = container.pageItems[i];
            if (item.name === "SeamlyFrame") {
                return item;
            }
            if (item.typename === "GroupItem") {
                var found = findFrame(item);
                if (found !== null) {
                    return found;
                }
            }
        }
        return null;
    }

    // Single anchor points draw nothing but count for the bounds. Empty groups are left over by the import.
    function removeStrays(container) {
        for (var i = container.pageItems.length - 1; i >= 0; i--) {
            var item = container.pageItems[i];
            if (item.typename === "PathItem" && item.pathPoints.length < 2) {
                item.remove();
            } else if (item.typename === "GroupItem") {
                removeStrays(item);
                if (item.pageItems.length === 0) {
                    item.remove();
                }
            }
        }
    }

    function removeFrame(container) {
        for (var i = container.pageItems.length - 1; i >= 0; i--) {
            var item = container.pageItems[i];
            if (item.name === "SeamlyFrame") {
                item.remove();
                return true;
            }
            if (item.typename === "GroupItem" && removeFrame(item)) {
                return true;
            }
        }
        return false;
    }

    // Illustrator's canvas is 16383 pt wide. A row of artboards wraps before that, and an artboard that
    // Illustrator still refuses (the canvas does not start where the first artboard does) also starts a new row.
    var MAX_ROW_WIDTH = 16000;
    var CANVAS_HALF = 16383 / 2;
    var CANVAS_MARGIN = 100;

    // Lays artboards out in rows, left to right and top to bottom, with the same gap everywhere.
    function Layout(doc, gap, fresh) {
        this.doc = doc;
        this.gap = gap;
        this.fresh = fresh;
        this.rowHeight = 0;
        if (fresh) {
            // A new document's artboard sits in the middle of the canvas: start in the canvas' top left corner.
            var r0 = doc.artboards[0].artboardRect;
            var cx = (r0[0] + r0[2]) / 2;
            var cy = (r0[1] + r0[3]) / 2;
            this.x0 = cx - CANVAS_HALF + CANVAS_MARGIN;
            this.top = cy + CANVAS_HALF - CANVAS_MARGIN;
        } else {
            // Below everything that is already there.
            var left = null;
            var bottom = null;
            for (var i = 0; i < doc.artboards.length; i++) {
                var r = doc.artboards[i].artboardRect;
                left = (left === null || r[0] < left) ? r[0] : left;
                bottom = (bottom === null || r[3] < bottom) ? r[3] : bottom;
            }
            this.x0 = left;
            this.top = bottom - gap;
        }
        this.x = this.x0;
    }

    Layout.prototype.newRow = function () {
        this.top = this.top - this.rowHeight - this.gap;
        this.x = this.x0;
        this.rowHeight = 0;
    };

    Layout.prototype.tryAdd = function (name, rect) {
        if (this.fresh) {
            // The new document's own first artboard takes the first block.
            var first = this.doc.artboards[0];
            first.artboardRect = rect;
            first.name = name;
            this.fresh = false;
            return true;
        }
        try {
            var board = this.doc.artboards.add(rect);
            board.name = name;
            return true;
        } catch (e) {
            return false;
        }
    };

    // The rectangle of the new artboard, or null when the canvas is full.
    Layout.prototype.place = function (name, width, height) {
        if (this.x > this.x0 && this.x - this.x0 + width > MAX_ROW_WIDTH) {
            this.newRow();
        }
        var rect = [this.x, this.top, this.x + width, this.top - height];
        if (!this.tryAdd(name, rect)) {
            if (this.x === this.x0) {
                return null;
            }
            this.newRow();
            rect = [this.x, this.top, this.x + width, this.top - height];
            if (!this.tryAdd(name, rect)) {
                return null;
            }
        }
        this.x += width + this.gap;
        this.rowHeight = Math.max(this.rowHeight, height);
        return rect;
    };

    // Largest blocks first, so the rows waste the least space. Same height keeps the Seamly2D order.
    function sortedBlocks(blocks) {
        var list = [];
        for (var i = 0; i < blocks.length; i++) {
            list.push({index: i, block: blocks[i]});
        }
        list.sort(function (a, b) {
            return (b.block.height - a.block.height) || (a.index - b.index);
        });
        var out = [];
        for (var k = 0; k < list.length; k++) {
            out.push(list[k].block);
        }
        return out;
    }

    var result;
    try {
        app.userInteractionLevel = UserInteractionLevel.DONTDISPLAYALERTS;

        var doc = null;
        var fresh = false;
        if (cfg.newDocument) {
            doc = app.documents.add(DocumentColorSpace.RGB);
            fresh = true;
        } else {
            doc = findOpenDocument(cfg.file);
            if (doc === null) {
                var aiFile = new File(cfg.file);
                if (!aiFile.exists) {
                    throw new Error("file not found: " + cfg.file);
                }
                doc = app.open(aiFile);
            }
        }
        doc.activate();
        app.coordinateSystem = CoordinateSystem.DOCUMENTCOORDINATESYSTEM;

        var done = 0;
        var documents = 1;
        var layout = new Layout(doc, cfg.gap, fresh);
        var blocks = sortedBlocks(cfg.blocks);
        for (var b = 0; b < blocks.length; b++) {
            var block = blocks[b];
            var rect = layout.place(block.name, block.width, block.height);
            if (rect === null) {
                // The canvas is full: go on in a new document.
                doc = app.documents.add(DocumentColorSpace.RGB);
                doc.activate();
                documents++;
                layout = new Layout(doc, cfg.gap, true);
                rect = layout.place(block.name, block.width, block.height);
                if (rect === null) {
                    throw new Error("the draft block \"" + block.name + "\" is larger than the Illustrator canvas");
                }
            }

            var layer = layerNamed(doc, block.name);
            var group = importSvg(layer, new File(block.svg));
            group.name = block.name;

            // Scale to 1:1 and place by the invisible frame, which is exactly the size of the artboard.
            // The bounds of the whole group would also count stray points outside the frame.
            removeStrays(group);
            var frame = findFrame(group);
            var fb = frame !== null ? frame.geometricBounds : group.geometricBounds;
            var factor = block.width / (fb[2] - fb[0]) * 100;
            if (Math.abs(factor - 100) > 0.001) {
                group.resize(factor, factor, true, true, true, true, factor, Transformation.TOPLEFT);
                fb = frame !== null ? frame.geometricBounds : group.geometricBounds;
            }
            group.translate(rect[0] - fb[0], rect[1] - fb[1]);
            removeFrame(group);
            done++;
        }
        result = "OK:" + done + ":" + documents;
    } catch (e) {
        result = "ERR:" + e.message;
    } finally {
        app.coordinateSystem = oldCoordinates;
        app.userInteractionLevel = oldInteraction;
    }
    return result;
})(SEAMLY_CONFIG);
