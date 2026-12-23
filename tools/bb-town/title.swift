// title <repository root>
// Builds Buttonbrook's load picture, games/bb-town/assets/artwork/splash.png
// and splash.ppm (320 x 240), and the picture its launcher icon is cut from,
// assets/launcher/source/bb-town.png (20 x 20), from two things:
//
//   tools/bb-town/title-town.png   a frame of the game itself, as its renderer
//                                  drew it at 320 x 240 with the interface off
//   assets/launcher/source/Fredoka.ttf   the lettering (SIL OFL, beside it)
//
// Nothing is resampled: the frame is used pixel for pixel and the lettering is
// drawn straight onto the same grid. The icon is Pip's face from that frame,
// reduced once, here: every third pixel of a 60 x 60 square, so each icon
// pixel is one pixel of the game's own picture. Run it with
//
//   swift tools/bb-town/title.swift "$PWD"
//
// and then python tools/build-launcher-art.py, which makes the launcher's
// files from the icon. games/bb-town/README.md says how the frame was taken.
import Foundation
import CoreText
import CoreGraphics
import ImageIO
import UniformTypeIdentifiers

let args = CommandLine.arguments
guard args.count == 2 else { FileHandle.standardError.write("usage: title <repository root>\n".data(using: .utf8)!); exit(2) }
let root = URL(fileURLWithPath: args[1])
func fail(_ message: String) -> Never { FileHandle.standardError.write((message + "\n").data(using: .utf8)!); exit(1) }

let width = 320, height = 240
// A calibrated television shows the middle of the picture, so the lettering
// stays inside the smallest area a console may have (256 x 192).
let title = "Buttonbrook", size: CGFloat = 43, baseline: CGFloat = 178, weight: CGFloat = 700
// The square of the frame that holds Pip's face, and how far apart the pixels
// the icon takes from it are.
let iconX = 128, iconY = 88, iconStep = 3, iconSize = 20

guard let source = CGImageSourceCreateWithURL(root.appendingPathComponent("tools/bb-town/title-town.png") as CFURL, nil),
      let town = CGImageSourceCreateImageAtIndex(source, 0, nil), town.width == width, town.height == height
else { fail("tools/bb-town/title-town.png must be a 320 x 240 PNG") }

let space = CGColorSpace(name: CGColorSpace.sRGB)!
guard let context = CGContext(data: nil, width: width, height: height, bitsPerComponent: 8, bytesPerRow: width * 4,
                              space: space, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue) else { fail("no bitmap") }
context.interpolationQuality = .none
context.draw(town, in: CGRect(x: 0, y: 0, width: width, height: height))

func writePNG(_ image: CGImage, _ url: URL) {
  try? FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
  guard let png = CGImageDestinationCreateWithURL(url as CFURL, UTType.png.identifier as CFString, 1, nil) else { fail("cannot write \(url.path)") }
  CGImageDestinationAddImage(png, image, nil)
  if !CGImageDestinationFinalize(png) { fail("cannot write \(url.path)") }
}

// The icon, before anything is drawn over the frame.
do {
  guard let frame = context.data?.bindMemory(to: UInt8.self, capacity: width * height * 4) else { fail("no frame") }
  var icon = [UInt8](repeating: 255, count: iconSize * iconSize * 4)
  for y in 0..<iconSize { for x in 0..<iconSize {
    let from = ((iconY + y * iconStep + iconStep / 2) * width + iconX + x * iconStep + iconStep / 2) * 4
    for c in 0..<3 { icon[(y * iconSize + x) * 4 + c] = frame[from + c] }
  } }
  guard let small = CGContext(data: &icon, width: iconSize, height: iconSize, bitsPerComponent: 8, bytesPerRow: iconSize * 4,
                              space: space, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)?.makeImage() else { fail("no icon") }
  writePNG(small, root.appendingPathComponent("assets/launcher/source/bb-town.png"))
}

// The lettering's outline, as one path centred on the picture.
guard let provider = CGDataProvider(url: root.appendingPathComponent("assets/launcher/source/Fredoka.ttf") as CFURL),
      let face = CGFont(provider) else { fail("assets/launcher/source/Fredoka.ttf is missing") }
let variations = [NSNumber(value: 0x77676874): NSNumber(value: Double(weight))] as CFDictionary   // 'wght'
let descriptor = CTFontDescriptorCreateWithAttributes([kCTFontVariationAttribute: variations] as CFDictionary)
let font = CTFontCreateWithGraphicsFont(face, size, nil, descriptor)
let line = CTLineCreateWithAttributedString(NSAttributedString(string: title, attributes: [.init(kCTFontAttributeName as String): font]))
let letters = CGMutablePath()
for run in CTLineGetGlyphRuns(line) as! [CTRun] {
  let count = CTRunGetGlyphCount(run)
  var glyphs = [CGGlyph](repeating: 0, count: count), places = [CGPoint](repeating: .zero, count: count)
  CTRunGetGlyphs(run, CFRange(location: 0, length: count), &glyphs)
  CTRunGetPositions(run, CFRange(location: 0, length: count), &places)
  for i in 0..<count {
    guard let outline = CTFontCreatePathForGlyph(font, glyphs[i], nil) else { continue }
    letters.addPath(outline, transform: CGAffineTransform(translationX: places[i].x, y: places[i].y))
  }
}
let box = letters.boundingBoxOfPath
if box.width > 250 { fail("the lettering is \(Int(box.width)) pixels wide: it must fit 250") }
var place = CGAffineTransform(translationX: (CGFloat(width) - box.width) / 2 - box.minX, y: baseline)
let text = letters.copy(using: &place)!

func colour(_ r: CGFloat, _ g: CGFloat, _ b: CGFloat, _ a: CGFloat = 1) -> CGColor { CGColor(colorSpace: space, components: [r / 255, g / 255, b / 255, a])! }
func stroke(_ path: CGPath, _ thickness: CGFloat, _ ink: CGColor, down: CGFloat = 0) {
  context.saveGState()
  context.translateBy(x: 0, y: -down)
  context.addPath(path); context.setLineWidth(thickness); context.setLineJoin(.round); context.setStrokeColor(ink); context.strokePath()
  context.addPath(path); context.setFillColor(ink); context.fillPath()
  context.restoreGState()
}
// A soft shadow on the town, the dark edge with its drop, a cream rim, then
// the letters: warm cream running down to gold, with a lighter top edge.
stroke(text, 11, colour(40, 24, 30, 0.28), down: 3)
stroke(text, 7.5, colour(74, 38, 34), down: 3)
stroke(text, 7.5, colour(96, 48, 38))
stroke(text, 2.5, colour(255, 250, 232))
context.saveGState()
context.addPath(text); context.clip()
let gradient = CGGradient(colorsSpace: space, colors: [colour(255, 247, 214), colour(255, 214, 110), colour(250, 170, 66)] as CFArray, locations: [0, 0.55, 1])!
let bounds = text.boundingBoxOfPath
context.drawLinearGradient(gradient, start: CGPoint(x: 0, y: bounds.maxY), end: CGPoint(x: 0, y: bounds.minY), options: [])
context.restoreGState()

guard let image = context.makeImage(), let bytes = context.data else { fail("no image") }
let folder = root.appendingPathComponent("games/bb-town/assets/artwork")
// The PNG is for people and the dashboard, the PPM for the game.
writePNG(image, folder.appendingPathComponent("splash.png"))
var ppm = Data("P6\n\(width) \(height)\n255\n".utf8)
let pixels = bytes.bindMemory(to: UInt8.self, capacity: width * height * 4)
for i in 0..<(width * height) { ppm.append(pixels[i * 4]); ppm.append(pixels[i * 4 + 1]); ppm.append(pixels[i * 4 + 2]) }
do { try ppm.write(to: folder.appendingPathComponent("splash.ppm")) } catch { fail("cannot write splash.ppm") }
print("Buttonbrook load picture: \(width) x \(height), lettering \(Int(bounds.width)) x \(Int(bounds.height)) at \(Int(bounds.minX)),\(Int(bounds.minY))")
