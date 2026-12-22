// ui-atlas <repository root> <output root>
// Builds the interface atlas described in docs/ui-service.md. Run it through
// tools/build-ui-atlas.sh.
//
// The font is rasterised straight onto the console's pixel grid (nothing is
// resampled), anti-aliased, and packed with the hand-drawn masks into one
// coverage atlas. A texel is white at one of sixteen opacities. Every cell has
// a one-texel clear gutter.
import Foundation
import CoreText
import CoreGraphics
import ImageIO
import UniformTypeIdentifiers
import CryptoKit

let args = CommandLine.arguments
guard args.count == 3 else { FileHandle.standardError.write("usage: ui-atlas <repository root> <output root>\n".data(using: .utf8)!); exit(2) }
let root = URL(fileURLWithPath: args[1]), outRoot = URL(fileURLWithPath: args[2])
let fontPath = "assets/ui/source/Nunito.woff2", shapesPath = "assets/ui/shapes.txt"
let headerPath = "src/ui_atlas.h", atlasPath = "assets/ui/atlas.png"
let previewPath = "assets/ui/atlas-4x.png", manifestPath = "assets/ui/manifest.json"

// The faces. Changing a size or line height changes every game's layout, so
// it is an ABI change: see docs/ui-service.md.
struct FaceSpec { let name: String; let size: Double; let weight: Double; let line: Int }
let faceSpecs = [FaceSpec(name: "text", size: 10, weight: 700, line: 12),
                 FaceSpec(name: "bold", size: 11, weight: 800, line: 13)]
let extras: [Unicode.Scalar] = ["’", "‘", "“", "”", "…", "·", "×", "é", "–", "—"]
// Signs that do not stand on the baseline move up or down by less than a
// texel to where their strokes fall most nearly on whole rows. Letters are not
// moved sideways in the same way: it sharpens stems but makes spacing uneven.
let floating: Set<Unicode.Scalar> = ["+", "=", "-", "–", "—", "·", "×", "~", "<", ">", "*"]
let atlasWidth = 256, levels = 16

func fail(_ message: String) -> Never { FileHandle.standardError.write((message + "\n").data(using: .utf8)!); exit(1) }

struct Cell { var name: String; var w: Int; var h: Int; var level: [UInt8]; var x = 0; var y = 0 }
struct Glyph { var code: UInt32; var cell: Int; var left: Int; var top: Int; var advance: Int }
struct Face { var spec: FaceSpec; var ascent: Int; var descent: Int; var capHeight: Int; var xHeight: Int; var glyphs: [Glyph] }
var cells: [Cell] = []

// Coverage 0...255 to one of sixteen levels: 0 clear, 15 solid.
func level(_ v: Int) -> UInt8 { return UInt8((v * (levels - 1) + 127) / 255) }

let fontData = try! Data(contentsOf: root.appendingPathComponent(fontPath))
guard let descriptors = CTFontManagerCreateFontDescriptorsFromData(fontData as CFData) as? [CTFontDescriptor], !descriptors.isEmpty else { fail("cannot read \(fontPath)") }
let weightAxis = NSNumber(value: 2003265652)  // 'wght'

func rasterise(_ spec: FaceSpec) -> Face {
  let variation = CTFontDescriptorCreateCopyWithVariation(descriptors[0], weightAxis, CGFloat(spec.weight))
  let font = CTFontCreateWithFontDescriptor(variation, CGFloat(spec.size), nil)
  // Stretch the outlines a few percent upright so the lower-case height is a
  // whole number of texels, which keeps the tops of the letters sharp. Widths
  // and advances stay the font's own.
  let stretch = CTFontGetXHeight(font).rounded() / CTFontGetXHeight(font)
  var face = Face(spec: spec, ascent: Int((CTFontGetAscent(font) * stretch).rounded(.up)),
                  descent: Int((CTFontGetDescent(font) * stretch).rounded(.up)),
                  capHeight: Int((CTFontGetCapHeight(font) * stretch).rounded()),
                  xHeight: Int(CTFontGetXHeight(font).rounded()), glyphs: [])
  let scalars = (32...126).map { Unicode.Scalar($0)! } + extras.sorted { $0.value < $1.value }
  for scalar in scalars {
    var units = Array(String(scalar).utf16)
    var glyphs = [CGGlyph](repeating: 0, count: units.count)
    guard CTFontGetGlyphsForCharacters(font, &units, &glyphs, units.count), glyphs[0] != 0 else { fail("\(fontPath) has no glyph for U+\(String(scalar.value, radix: 16))") }
    var advanceSize = CGSize.zero; CTFontGetAdvancesForGlyphs(font, .horizontal, glyphs, &advanceSize, 1)
    var box = CGRect.zero; CTFontGetBoundingRectsForGlyphs(font, .horizontal, glyphs, &box, 1)
    let advance = Int(advanceSize.width.rounded())
    let blank = Glyph(code: scalar.value, cell: -1, left: 0, top: 0, advance: advance)
    if box.isNull || box.isInfinite || box.width <= 0 || box.height <= 0 { face.glyphs.append(blank); continue }
    let x0 = Int(floor(box.minX)) - 2, y0 = Int(floor(box.minY * stretch)) - 2
    let w = Int(ceil(box.maxX)) + 2 - x0, h = Int(ceil(box.maxY * stretch)) + 2 - y0
    var best = [UInt8](repeating: 0, count: w * h), bestScore = -1.0
    let shifts = floating.contains(scalar) ? Array(stride(from: -0.5, to: 0.5, by: 0.125)) : [0.0]
    for shift in shifts {
      var trial = [UInt8](repeating: 0, count: w * h)
      let context = CGContext(data: &trial, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w, space: CGColorSpaceCreateDeviceGray(), bitmapInfo: CGImageAlphaInfo.none.rawValue)!
      context.setShouldAntialias(true); context.setShouldSmoothFonts(false)
      context.setShouldSubpixelPositionFonts(true); context.setShouldSubpixelQuantizeFonts(false)
      context.setFillColor(gray: 1, alpha: 1)
      context.translateBy(x: CGFloat(-x0), y: CGFloat(Double(-y0) + shift)); context.scaleBy(x: 1, y: stretch)
      var position = CGPoint.zero
      CTFontDrawGlyphs(font, glyphs, &position, 1, context)
      // Sharpest wins; of equals, the least moved.
      var score = -0.001 * abs(shift)
      for v in trial { score += Double(v) * Double(v) / 65025 }
      if score > bestScore { bestScore = score; best = trial }
    }
    // Trim to the ink.
    var minX = w, maxX = -1, minY = h, maxY = -1
    for j in 0..<h { for i in 0..<w where level(Int(best[j * w + i])) != 0 { minX = min(minX, i); maxX = max(maxX, i); minY = min(minY, j); maxY = max(maxY, j) } }
    if maxX < 0 { face.glyphs.append(blank); continue }
    let cw = maxX - minX + 1, ch = maxY - minY + 1
    var trimmed = [UInt8](repeating: 0, count: cw * ch)
    for j in 0..<ch { for i in 0..<cw { trimmed[j * cw + i] = level(Int(best[(minY + j) * w + minX + i])) } }
    cells.append(Cell(name: "\(spec.name):U+\(String(scalar.value, radix: 16))", w: cw, h: ch, level: trimmed))
    // left: pen to the cell's left edge. top: baseline up to the cell's top row.
    face.glyphs.append(Glyph(code: scalar.value, cell: cells.count - 1, left: x0 + minX, top: y0 + h - minY, advance: advance))
  }
  return face
}
var faces = faceSpecs.map(rasterise)

// Hand-drawn masks and glyphs.
var shapes: [(String, Int)] = []
var pending: (kind: String, fields: [String])? = nil
var rows: [String] = []
func flush() {
  guard let item = pending else { return }
  guard !rows.isEmpty else { fail("\(item.fields.joined(separator: " ")) has no rows") }
  let w = rows[0].count
  var data: [UInt8] = []
  for row in rows {
    guard row.count == w else { fail("ragged rows in \(item.fields.joined(separator: " "))") }
    for c in row { guard c == "W" || c == "." else { fail("unknown texel \(c) in \(item.fields.joined(separator: " "))") }; data.append(c == "W" ? UInt8(levels - 1) : 0) }
  }
  cells.append(Cell(name: item.fields[1], w: w, h: rows.count, level: data))
  if item.kind == "mask" { shapes.append((item.fields[1], cells.count - 1)) } else {
    guard item.fields.count == 5, let code = UInt32(item.fields[1], radix: 16), let left = Int(item.fields[2]), let top = Int(item.fields[3]), let advance = Int(item.fields[4]) else { fail("glyph needs <hex code> <left> <top> <advance>") }
    cells[cells.count - 1].name = "glyph:U+" + item.fields[1]
    for f in faces.indices { faces[f].glyphs.append(Glyph(code: code, cell: cells.count - 1, left: left, top: top, advance: advance)) }
  }
  pending = nil; rows = []
}
for raw in try! String(contentsOf: root.appendingPathComponent(shapesPath), encoding: .utf8).split(separator: "\n", omittingEmptySubsequences: false) {
  let line = String(raw)
  if line.hasPrefix("#") { continue }
  let parts = line.split(separator: " ").map(String.init)
  if line.isEmpty { flush(); continue }
  switch parts[0] {
  case "mask", "glyph": flush(); pending = (parts[0], parts)
  case "circle":
    flush()
    guard parts.count == 3, let d = Int(parts[2]) else { fail("circle needs <name> <size>") }
    let r = Double(d) / 2
    var data = [UInt8](repeating: 0, count: d * d)
    for j in 0..<d { for i in 0..<d { let dx = Double(i) + 0.5 - r, dy = Double(j) + 0.5 - r; if dx * dx + dy * dy <= r * r { data[j * d + i] = UInt8(levels - 1) } } }
    cells.append(Cell(name: parts[1], w: d, h: d, level: data)); shapes.append((parts[1], cells.count - 1))
  default:
    guard pending != nil else { fail("unexpected line in \(shapesPath): \(line)") }
    rows.append(line)
  }
}
flush()
for name in ["box", "ring", "cap"] where !shapes.contains(where: { $0.0 == name }) { fail("\(shapesPath) must define \(name)") }
for f in faces.indices {
  faces[f].glyphs.sort { $0.code < $1.code }
  for i in 0..<95 where faces[f].glyphs[i].code != UInt32(32 + i) { fail("ASCII glyphs must come first") }
}

// Shelf packing, tallest first, one clear texel around every cell.
let order = cells.indices.sorted { cells[$0].h != cells[$1].h ? cells[$0].h > cells[$1].h : $0 < $1 }
var penX = 1, penY = 1, shelf = 0
for i in order {
  if penX + cells[i].w + 1 > atlasWidth { penX = 1; penY += shelf + 1; shelf = 0 }
  cells[i].x = penX; cells[i].y = penY; penX += cells[i].w + 1; shelf = max(shelf, cells[i].h)
}
var atlasHeight = 1; while atlasHeight < penY + shelf + 1 { atlasHeight *= 2 }
guard atlasHeight <= 256 else { fail("atlas is taller than 256 texels") }
var atlas = [UInt8](repeating: 0, count: atlasWidth * atlasHeight)
for c in cells { for j in 0..<c.h { for i in 0..<c.w { atlas[(c.y + j) * atlasWidth + c.x + i] = c.level[j * c.w + i] } } }

func write(_ path: String, _ data: Data) {
  let url = outRoot.appendingPathComponent(path)
  try! FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
  try! data.write(to: url)
}
func sha256(_ data: Data) -> String { return SHA256.hash(data: data).map { String(format: "%02x", $0) }.joined() }
func rect(_ g: Glyph) -> (Int, Int, Int, Int) { return g.cell < 0 ? (0, 0, 0, 0) : (cells[g.cell].x, cells[g.cell].y, cells[g.cell].w, cells[g.cell].h) }

// The compiled atlas.
let glyphCount = faces[0].glyphs.count
var header = "/* Generated by tools/build-ui-atlas.sh from assets/ui. Do not edit.\n"
header += "   Nunito is under the SIL Open Font Licence: assets/ui/source/OFL.txt. */\n"
header += "#ifndef CHIRKY_UI_ATLAS_H\n#define CHIRKY_UI_ATLAS_H\n#include <stdint.h>\n"
header += "enum { UI_ATLAS_WIDTH=\(atlasWidth), UI_ATLAS_HEIGHT=\(atlasHeight), UI_ATLAS_LEVELS=\(levels), UI_FACE_COUNT=\(faces.count), UI_GLYPH_COUNT=\(glyphCount) };\n"
header += "/* x,y,w,h: the cell in the atlas, top-left origin; w is 0 for a blank.\n"
header += "   left: pen to the cell's left edge. top: baseline up to the cell's top row.\n"
header += "   Glyphs are sorted by code; the first 95 are ASCII 32 to 126. */\n"
header += "struct ui_glyph { uint16_t code; uint8_t x,y,w,h; int8_t left,top; uint8_t advance; };\n"
header += "struct ui_face { uint8_t line,ascent,descent,cap_height,x_height; struct ui_glyph glyphs[UI_GLYPH_COUNT]; };\n"
header += "struct ui_shape { uint8_t x,y,w,h; };\n"
header += "static const struct ui_face ui_faces[UI_FACE_COUNT]={\n"
for f in faces {
  header += "/* \(f.spec.name): Nunito \(Int(f.spec.size)) px, weight \(Int(f.spec.weight)) */\n"
  header += "{\(f.spec.line),\(f.ascent),\(f.descent),\(f.capHeight),\(f.xHeight),{\n"
  for (i, g) in f.glyphs.enumerated() {
    let r = rect(g)
    header += "{\(g.code),\(r.0),\(r.1),\(r.2),\(r.3),\(g.left),\(g.top),\(g.advance)}," + (i % 6 == 5 ? "\n" : "")
  }
  header += "}},\n"
}
header += "};\n"
for (name, i) in shapes { header += "static const struct ui_shape ui_shape_\(name)={\(cells[i].x),\(cells[i].y),\(cells[i].w),\(cells[i].h)};\n" }
header += "/* Opacity levels 0 to 15, two texels to a byte with the left texel in the\n   high four bits, rows from the top. */\n"
header += "static const uint8_t ui_atlas_levels[UI_ATLAS_WIDTH*UI_ATLAS_HEIGHT/2]={\n"
for i in stride(from: 0, to: atlas.count, by: 2) {
  header += "\(Int(atlas[i]) << 4 | Int(atlas[i + 1]))," + (i % 64 == 62 ? "\n" : "")
}
header += "};\n#endif\n"
let headerData = header.data(using: .utf8)!
write(headerPath, headerData)

// The same texels as an 8-bit grey PNG (0 clear, 255 solid). Written with
// stored deflate blocks so the bytes do not depend on a compression library.
func crc32(_ bytes: [UInt8]) -> UInt32 {
  var c: UInt32 = 0xffffffff
  for b in bytes { c ^= UInt32(b); for _ in 0..<8 { c = (c & 1) != 0 ? 0xedb88320 ^ (c >> 1) : c >> 1 } }
  return ~c
}
func be(_ v: UInt32) -> [UInt8] { return [UInt8(v >> 24), UInt8((v >> 16) & 255), UInt8((v >> 8) & 255), UInt8(v & 255)] }
func chunk(_ type: String, _ body: [UInt8]) -> [UInt8] { let tagged = Array(type.utf8) + body; return be(UInt32(body.count)) + tagged + be(crc32(tagged)) }
var raw: [UInt8] = []
for j in 0..<atlasHeight { raw.append(0); for i in 0..<atlasWidth { raw.append(atlas[j * atlasWidth + i] * 17) } }
var deflate: [UInt8] = [0x78, 0x01], a: UInt32 = 1, b: UInt32 = 0
for start in stride(from: 0, to: raw.count, by: 65535) {
  let end = min(start + 65535, raw.count), n = end - start
  deflate += [end == raw.count ? 1 : 0, UInt8(n & 255), UInt8(n >> 8), UInt8(~n & 255), UInt8((~n >> 8) & 255)] + raw[start..<end]
}
for v in raw { a = (a + UInt32(v)) % 65521; b = (b + a) % 65521 }
deflate += be(b << 16 | a)
let png: [UInt8] = [137, 80, 78, 71, 13, 10, 26, 10] + chunk("IHDR", be(UInt32(atlasWidth)) + be(UInt32(atlasHeight)) + [8, 0, 0, 0, 0]) + chunk("IDAT", deflate) + chunk("IEND", [])
write(atlasPath, Data(png))

// Preview for review only: the atlas at 4x, cream on a grey check, so faint
// texels show. Not hashed, because its encoder is the system's.
let K = 4
var big = [UInt8](repeating: 0, count: atlasWidth * K * atlasHeight * K * 4)
for j in 0..<atlasHeight * K { for i in 0..<atlasWidth * K {
  let alpha = Int(atlas[(j / K) * atlasWidth + i / K]) * 17, ground = ((i / K + j / K) & 1) == 0 ? 72 : 64, d = (j * atlasWidth * K + i) * 4
  for (k, ink) in [255, 248, 228].enumerated() { big[d + k] = UInt8((ink * alpha + ground * (255 - alpha)) / 255) }
  big[d + 3] = 255
} }
let image = CGContext(data: &big, width: atlasWidth * K, height: atlasHeight * K, bitsPerComponent: 8, bytesPerRow: atlasWidth * K * 4, space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!.makeImage()!
let previewURL = outRoot.appendingPathComponent(previewPath)
let destination = CGImageDestinationCreateWithURL(previewURL as CFURL, UTType.png.identifier as CFString, 1, nil)!
CGImageDestinationAddImage(destination, image, nil); CGImageDestinationFinalize(destination)

// The manifest.
func source(_ path: String) -> String { return sha256(try! Data(contentsOf: root.appendingPathComponent(path))) }
let system = ProcessInfo.processInfo.operatingSystemVersion
var manifest = "{\n  \"version\": 1,\n  \"command\": \"sh tools/build-ui-atlas.sh\",\n"
manifest += "  \"generator\": { \"rasteriser\": \"CoreText\", \"macOS\": \"\(system.majorVersion).\(system.minorVersion).\(system.patchVersion)\" },\n"
manifest += "  \"atlas\": { \"width\": \(atlasWidth), \"height\": \(atlasHeight), \"gutter\": 1, \"levels\": \(levels), \"texelsPerPixel\": 1, \"cells\": \(cells.count) },\n"
manifest += "  \"glyph\": [\"code\", \"x\", \"y\", \"w\", \"h\", \"left\", \"top\", \"advance\"],\n"
manifest += "  \"faces\": [\n"
for (n, f) in faces.enumerated() {
  manifest += "    { \"name\": \"\(f.spec.name)\", \"family\": \"Nunito\", \"size\": \(Int(f.spec.size)), \"weight\": \(Int(f.spec.weight)), \"line\": \(f.spec.line), \"ascent\": \(f.ascent), \"descent\": \(f.descent), \"capHeight\": \(f.capHeight), \"xHeight\": \(f.xHeight),\n      \"glyphs\": [\n"
  for (i, g) in f.glyphs.enumerated() {
    let r = rect(g)
    manifest += "        [\(g.code), \(r.0), \(r.1), \(r.2), \(r.3), \(g.left), \(g.top), \(g.advance)]" + (i + 1 < f.glyphs.count ? ",\n" : "\n")
  }
  manifest += "      ] }" + (n + 1 < faces.count ? ",\n" : "\n")
}
manifest += "  ],\n  \"shapes\": {\n"
for (n, (name, i)) in shapes.enumerated() { manifest += "    \"\(name)\": [\(cells[i].x), \(cells[i].y), \(cells[i].w), \(cells[i].h)]" + (n + 1 < shapes.count ? ",\n" : "\n") }
manifest += "  },\n  \"hashes\": {\n"
manifest += "    \"\(fontPath)\": \"\(source(fontPath))\",\n    \"\(shapesPath)\": \"\(source(shapesPath))\",\n"
manifest += "    \"\(headerPath)\": \"\(sha256(headerData))\",\n    \"\(atlasPath)\": \"\(sha256(Data(png)))\"\n  }\n}\n"
write(manifestPath, manifest.data(using: .utf8)!)
print("interface atlas \(atlasWidth)x\(atlasHeight), \(cells.count) cells, \(glyphCount) glyphs per face")
