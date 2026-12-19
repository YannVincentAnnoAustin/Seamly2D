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

    // Free place right of all artboards, in the row of the first artboard. Starts a new row below
    // when the canvas is full.
    function addArtboard(doc, name, width, height, gap, fresh) {
        if (fresh) {
            var first = doc.artboards[0];
            var r0 = first.artboardRect;
            first.artboardRect = [r0[0], r0[1], r0[0] + width, r0[1] - height];
            first.name = name;
            return first.artboardRect;
        }
        var top = doc.artboards[0].artboardRect[1];
        var right = null;
        var left = null;
        var bottom = null;
        for (var i = 0; i < doc.artboards.length; i++) {
            var r = doc.artboards[i].artboardRect;
            right = (right === null || r[2] > right) ? r[2] : right;
            left = (left === null || r[0] < left) ? r[0] : left;
            bottom = (bottom === null || r[3] < bottom) ? r[3] : bottom;
        }
        var rect = [right + gap, top, right + gap + width, top - height];
        var board;
        try {
            board = doc.artboards.add(rect);
        } catch (e) {
            rect = [left, bottom - gap, left + width, bottom - gap - height];
            board = doc.artboards.add(rect);
        }
        board.name = name;
        return rect;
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
        for (var b = 0; b < cfg.blocks.length; b++) {
            var block = cfg.blocks[b];
            var rect = addArtboard(doc, block.name, block.width, block.height, cfg.gap, fresh && b === 0);

            var layer = layerNamed(doc, block.name);
            var group = importSvg(layer, new File(block.svg));
            group.name = block.name;

            // Scale to 1:1. The SVG has an invisible frame exactly the size of the artboard, so the
            // bounds of the imported group are the bounds of the frame.
            var gb = group.geometricBounds;
            var factor = block.width / (gb[2] - gb[0]) * 100;
            if (Math.abs(factor - 100) > 0.001) {
                group.resize(factor, factor, true, true, true, true, factor, Transformation.TOPLEFT);
            }
            gb = group.geometricBounds;
            group.translate(rect[0] - gb[0], rect[1] - gb[1]);
            removeFrame(group);
            done++;
        }
        result = "OK:" + done;
    } catch (e) {
        result = "ERR:" + e.message;
    } finally {
        app.coordinateSystem = oldCoordinates;
        app.userInteractionLevel = oldInteraction;
    }
    return result;
})(SEAMLY_CONFIG);
