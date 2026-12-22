// A stand-in for Adobe Illustrator's scripting objects, as far as the scripts of Seamly2D use them.
// It runs a script (ExtendScript, .jsx) in Node.js and prints what the script made as JSON:
//   { "result": "OK:2:1", "ascii": true, "es3": true,
//     "documents": [ { "layers": ["bottom", ..., "top"], "artboards": [ {"name": "...", "rect": [l, t, r, b]} ],
//                      "items": {"layer": count}, "groups": {"layer": ["name of group", ...]} } ] }
// With a second argument the first document is also written as SVG, to look at.
//
//   node mock_illustrator.js script.jsx [picture.svg]
var fs = require('fs');
var vm = require('vm');

function collection(make) {
    var list = [];
    list.add = function () {
        var made = make.apply(null, arguments);
        list.push(made);
        return made;
    };
    return list;
}

function pathItem() {
    var path = {typename: 'PathItem', closed: false, filled: false, stroked: true, opacity: 100, strokeDashes: []};
    path.pathPoints = collection(function () { return {}; });
    return path;
}

function groupItem() {
    var group = {typename: 'GroupItem', name: '', order: []};
    group.pathItems = collection(function () {
        var path = pathItem();
        group.order.push(path);
        return path;
    });
    group.textFrames = [];
    group.textFrames.pointText = function (anchor) {
        var frame = {typename: 'TextFrame', anchor: anchor, contents: '', textRange: {characterAttributes: {}}};
        group.textFrames.push(frame);
        group.order.push(frame);
        return frame;
    };
    return group;
}

function layer() {
    var made = {name: '', visible: true, locked: false};
    made.groupItems = collection(groupItem);
    return made;
}

// A new document: one layer, one artboard.
function document() {
    var doc = {activate: function () {}};
    doc.layers = collection(layer);
    doc.layers.add().name = 'Layer 1';
    doc.artboards = collection(function (rect) { return {artboardRect: rect, name: ''}; });
    doc.artboards.add([0, 0, 595, -842]);
    return doc;
}

var documents = [];
documents.add = function () {
    var doc = document();
    documents.push(doc);
    return doc;
};

var sandbox = {
    app: {
        coordinateSystem: 1,
        userInteractionLevel: 1,
        documents: documents,
        open: function () { throw new Error('the mock opens no files'); },
        // One bold font only, and not the first one a script is likely to ask for.
        textFonts: {getByName: function (name) {
            if (name !== 'Arial-BoldMT') {
                throw new Error('no such font');
            }
            return {name: name};
        }}
    },
    UserInteractionLevel: {DONTDISPLAYALERTS: 0},
    DocumentColorSpace: {RGB: 1},
    CoordinateSystem: {DOCUMENTCOORDINATESYSTEM: 2},
    PointType: {CORNER: 1},
    RGBColor: function () {},
    File: function (path) { this.fsName = path; this.exists = false; }
};

var source = fs.readFileSync(process.argv[2], 'utf8');
var withoutStrings = source.replace(/"(\\.|[^"\\])*"/g, '""');
var report = {
    result: String(vm.runInNewContext(source, sandbox)),
    ascii: !/[^\x00-\x7f]/.test(source),
    // ExtendScript is ES3: none of let, const, arrow functions, template strings.
    es3: !/\b(let|const)\s|=>|`/.test(withoutStrings),
    documents: []
};

function rgb(color) {
    return 'rgb(' + Math.round(color.red) + ',' + Math.round(color.green) + ',' + Math.round(color.blue) + ')';
}

function svgOf(doc) {
    var minX = 1e9, maxX = -1e9, minY = 1e9, maxY = -1e9;
    doc.artboards.forEach(function (board) {
        var r = board.artboardRect;
        minX = Math.min(minX, r[0]);
        maxX = Math.max(maxX, r[2]);
        maxY = Math.max(maxY, r[1]);
        minY = Math.min(minY, r[3]);
    });
    function x(v) { return (v - minX + 20).toFixed(2); }
    function y(v) { return (maxY - v + 20).toFixed(2); }
    var width = maxX - minX + 40;
    var height = maxY - minY + 40;
    var out = ['<svg xmlns="http://www.w3.org/2000/svg" width="' + width + '" height="' + height + '" viewBox="0 0 '
               + width + ' ' + height + '">',
               '<rect x="0" y="0" width="' + width + '" height="' + height + '" fill="#d8d8d8"/>'];
    doc.artboards.forEach(function (board) {
        var r = board.artboardRect;
        out.push('<rect x="' + x(r[0]) + '" y="' + y(r[1]) + '" width="' + (r[2] - r[0]) + '" height="'
                 + (r[1] - r[3]) + '" fill="#fff"/>');
    });
    doc.layers.forEach(function (made) {
        made.groupItems.forEach(function (group) {
            group.order.forEach(function (item) {
                if (item.typename === 'TextFrame') {
                    var attributes = item.textRange.characterAttributes;
                    out.push('<text x="' + x(item.anchor[0]) + '" y="' + y(item.anchor[1])
                             + '" font-family="Helvetica" font-size="' + attributes.size + '"'
                             + (attributes.textFont ? ' font-weight="bold"' : '') + ' fill="'
                             + rgb(attributes.fillColor) + '">'
                             + item.contents.replace(/&/g, '&amp;').replace(/</g, '&lt;') + '</text>');
                    return;
                }
                var p = item.pathPoints;
                var d = '';
                function curve(from, to) {
                    return ' C' + x(from.rightDirection[0]) + ' ' + y(from.rightDirection[1]) + ' '
                           + x(to.leftDirection[0]) + ' ' + y(to.leftDirection[1]) + ' '
                           + x(to.anchor[0]) + ' ' + y(to.anchor[1]);
                }
                for (var i = 0; i < p.length; i++) {
                    d += i === 0 ? 'M' + x(p[i].anchor[0]) + ' ' + y(p[i].anchor[1]) : curve(p[i - 1], p[i]);
                }
                if (item.closed && p.length > 0) {
                    d += curve(p[p.length - 1], p[0]) + ' Z';
                }
                out.push('<path d="' + d + '" fill="' + (item.filled ? rgb(item.fillColor) : 'none') + '" stroke="'
                         + (item.stroked ? rgb(item.strokeColor) : 'none') + '"'
                         + (item.stroked ? ' stroke-width="' + item.strokeWidth + '"' : '')
                         + (item.stroked && item.strokeDashes.length > 0
                                ? ' stroke-dasharray="' + item.strokeDashes.join(' ') + '"' : '')
                         + (item.opacity < 100 ? ' opacity="' + item.opacity / 100 + '"' : '') + '/>');
            });
        });
    });
    out.push('</svg>');
    return out.join('\n');
}

documents.forEach(function (doc) {
    var entry = {layers: [], artboards: [], items: {}, groups: {}};
    // add() puts a new layer on top of the others: the order of making is from the bottom to the top.
    doc.layers.forEach(function (made) {
        entry.layers.push(made.name);
        entry.items[made.name] = 0;
        entry.groups[made.name] = [];
        made.groupItems.forEach(function (group) {
            entry.items[made.name] += group.order.length;
            entry.groups[made.name].push(group.name);
        });
    });
    doc.artboards.forEach(function (board) {
        entry.artboards.push({name: board.name, rect: board.artboardRect});
    });
    report.documents.push(entry);
});

if (process.argv[3] && documents.length > 0) {
    fs.writeFileSync(process.argv[3], svgOf(documents[0]));
}
console.log(JSON.stringify(report));
