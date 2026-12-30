#!/usr/bin/env swift
// Generates Support/AppIcon.icns and Support/icon.png using the Light Table 2x2 dot mark from DESIGN.md.
import AppKit
import CoreGraphics
import Foundation

func renderIcon(px: Int) -> NSImage {
    let size = NSSize(width: px, height: px)
    let img = NSImage(size: size)
    img.lockFocus()
    guard let ctx = NSGraphicsContext.current?.cgContext else {
        img.unlockFocus()
        return img
    }

    let s = CGFloat(px)
    // Standard macOS Big Sur+ icon inset (~9.75% margin on each side -> 824/1024 inner tile)
    let inset = s * 0.09765625
    let cardRect = CGRect(x: inset, y: inset, width: s - inset * 2, height: s - inset * 2)
    let radius = cardRect.width * 0.2237
    let cardPath = CGPath(roundedRect: cardRect, cornerWidth: radius, cornerHeight: radius, transform: nil)

    // Soft drop shadow behind card
    ctx.saveGState()
    ctx.setShadow(
        offset: CGSize(width: 0, height: -s * 0.018),
        blur: s * 0.04,
        color: CGColor(srgbRed: 0.11, green: 0.10, blue: 0.09, alpha: 0.28)
    )
    ctx.addPath(cardPath)
    ctx.setFillColor(CGColor(srgbRed: 0.969, green: 0.965, blue: 0.953, alpha: 1.0)) // #F7F6F3
    ctx.fillPath()
    ctx.restoreGState()

    // Warm paper subtle vertical gradient inside card
    ctx.saveGState()
    ctx.addPath(cardPath)
    ctx.clip()
    let cs = CGColorSpace(name: CGColorSpace.sRGB)!
    let grad = CGGradient(
        colorsSpace: cs,
        colors: [
            CGColor(srgbRed: 0.988, green: 0.984, blue: 0.976, alpha: 1.0), // top warm paper highlight
            CGColor(srgbRed: 0.945, green: 0.937, blue: 0.922, alpha: 1.0), // bottom warm paper base
        ] as CFArray,
        locations: [0.0, 1.0]
    )!
    ctx.drawLinearGradient(
        grad,
        start: CGPoint(x: s * 0.5, y: cardRect.maxY),
        end: CGPoint(x: s * 0.5, y: cardRect.minY),
        options: []
    )
    ctx.restoreGState()

    // Hairline border around the card
    ctx.saveGState()
    ctx.addPath(cardPath)
    ctx.setStrokeColor(CGColor(srgbRed: 0.85, green: 0.835, blue: 0.805, alpha: 1.0))
    ctx.setLineWidth(max(1.0, s * 0.008))
    ctx.strokePath()
    ctx.restoreGState()

    // 2x2 dot mark centered in the card (dot #2 top-right in warm stamp orange #E0703A, others ink #1C1B19)
    let dotDia = cardRect.width * 0.245
    let pitch = cardRect.width * 0.355
    let cx = cardRect.midX
    let cy = cardRect.midY

    let inkTop = CGColor(srgbRed: 0.165, green: 0.157, blue: 0.145, alpha: 1.0)
    let inkBot = CGColor(srgbRed: 0.095, green: 0.090, blue: 0.082, alpha: 1.0)
    let stampTop = CGColor(srgbRed: 0.925, green: 0.502, blue: 0.278, alpha: 1.0)
    let stampBot = CGColor(srgbRed: 0.840, green: 0.392, blue: 0.184, alpha: 1.0) // #E0703A family

    let dots: [(CGFloat, CGFloat, Bool)] = [
        (cx - pitch * 0.5, cy + pitch * 0.5, false), // top-left (ink)
        (cx + pitch * 0.5, cy + pitch * 0.5, true),  // top-right (stamp orange)
        (cx - pitch * 0.5, cy - pitch * 0.5, false), // bottom-left (ink)
        (cx + pitch * 0.5, cy - pitch * 0.5, false), // bottom-right (ink)
    ]

    for (dx, dy, isStamp) in dots {
        let r = CGRect(x: dx - dotDia * 0.5, y: dy - dotDia * 0.5, width: dotDia, height: dotDia)
        let p = CGPath(ellipseIn: r, transform: nil)

        ctx.saveGState()
        ctx.setShadow(
            offset: CGSize(width: 0, height: -s * 0.008),
            blur: s * 0.016,
            color: CGColor(srgbRed: 0.11, green: 0.10, blue: 0.09, alpha: isStamp ? 0.26 : 0.18)
        )
        ctx.addPath(p)
        ctx.setFillColor(isStamp ? stampBot : inkBot)
        ctx.fillPath()
        ctx.restoreGState()

        ctx.saveGState()
        ctx.addPath(p)
        ctx.clip()
        let dg = CGGradient(
            colorsSpace: cs,
            colors: [isStamp ? stampTop : inkTop, isStamp ? stampBot : inkBot] as CFArray,
            locations: [0.0, 1.0]
        )!
        ctx.drawLinearGradient(
            dg,
            start: CGPoint(x: r.midX, y: r.maxY),
            end: CGPoint(x: r.midX, y: r.minY),
            options: []
        )
        ctx.restoreGState()
    }

    img.unlockFocus()
    return img
}

func savePNG(_ img: NSImage, to url: URL, px: Int) throws {
    guard let rep = NSBitmapImageRep(
        bitmapDataPlanes: nil,
        pixelsWide: px,
        pixelsHigh: px,
        bitsPerSample: 8,
        samplesPerPixel: 4,
        hasAlpha: true,
        isPlanar: false,
        colorSpaceName: .calibratedRGB,
        bytesPerRow: 0,
        bitsPerPixel: 0
    ) else {
        throw NSError(domain: "make-icon", code: 1)
    }
    rep.size = NSSize(width: px, height: px)
    NSGraphicsContext.saveGraphicsState()
    NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)
    img.draw(in: NSRect(x: 0, y: 0, width: px, height: px))
    NSGraphicsContext.restoreGraphicsState()
    guard let png = rep.representation(using: .png, properties: [:]) else {
        throw NSError(domain: "make-icon", code: 2)
    }
    try png.write(to: url)
}

let fm = FileManager.default
let supportDir = URL(fileURLWithPath: FileManager.default.currentDirectoryPath).appendingPathComponent("Support")
try fm.createDirectory(at: supportDir, withIntermediateDirectories: true)

let iconset = supportDir.appendingPathComponent("AppIcon.iconset")
try? fm.removeItem(at: iconset)
try fm.createDirectory(at: iconset, withIntermediateDirectories: true)

let specs: [(String, Int)] = [
    ("icon_16x16.png", 16),
    ("icon_16x16@2x.png", 32),
    ("icon_32x32.png", 32),
    ("icon_32x32@2x.png", 64),
    ("icon_128x128.png", 128),
    ("icon_128x128@2x.png", 256),
    ("icon_256x256.png", 256),
    ("icon_256x256@2x.png", 512),
    ("icon_512x512.png", 512),
    ("icon_512x512@2x.png", 1024),
]

for (name, px) in specs {
    let img = renderIcon(px: px)
    try savePNG(img, to: iconset.appendingPathComponent(name), px: px)
}

// Standalone 256px PNG for README hero
try savePNG(renderIcon(px: 256), to: supportDir.appendingPathComponent("icon.png"), px: 256)

let proc = Process()
proc.executableURL = URL(fileURLWithPath: "/usr/bin/iconutil")
proc.arguments = ["-c", "icns", iconset.path, "-o", supportDir.appendingPathComponent("AppIcon.icns").path]
try proc.run()
proc.waitUntilExit()
try? fm.removeItem(at: iconset)
guard proc.terminationStatus == 0 else {
    fputs("iconutil failed with status \(proc.terminationStatus)\n", stderr)
    exit(1)
}
print("Generated Support/AppIcon.icns and Support/icon.png")
