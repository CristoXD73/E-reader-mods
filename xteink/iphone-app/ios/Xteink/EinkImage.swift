import Foundation
import ImageIO
#if canImport(UIKit)
import UIKit
#elseif canImport(AppKit)
import AppKit
#endif

enum EinkImage {
    /// 0 is black, 1 is white: the middle of the very first rows.
    static func topShade(_ png: Data) -> Double {
        guard let source = CGImageSourceCreateWithData(png as CFData, nil), let image = CGImageSourceCreateImageAtIndex(source, 0, nil),
              let edge = image.cropping(to: CGRect(x: 0, y: 0, width: image.width, height: min(3, image.height))),
              let ctx = CGContext(data: nil, width: 1, height: 1, bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpaceCreateDeviceGray(), bitmapInfo: CGImageAlphaInfo.none.rawValue) else { return 1 }
        ctx.interpolationQuality = .medium
        ctx.draw(edge, in: CGRect(x: 0, y: 0, width: 1, height: 1))
        return Double(ctx.data!.load(as: UInt8.self)) / 255
    }

    static func page(title: String, subtitle: String = "Xteink X4 Pro") -> Data {
        render(width: 480, height: 800) { size in
            fill(CGRect(origin: .zero, size: size), white: 0.93)
            fill(CGRect(x: 36, y: 48, width: 408, height: 3), white: 0.12)
            draw(title, in: CGRect(x: 40, y: 320, width: 400, height: 140), size: 28, white: 0.08, bold: true)
            draw(subtitle, in: CGRect(x: 40, y: 470, width: 400, height: 40), size: 18, white: 0.28, bold: false)
            fill(CGRect(x: 36, y: 740, width: 408, height: 3), white: 0.12)
        }
    }

    static func png(from image: CGImage) -> Data {
        let data = NSMutableData()
        guard let dest = CGImageDestinationCreateWithData(data, "public.png" as CFString, 1, nil) else { return Data() }
        CGImageDestinationAddImage(dest, image, nil)
        CGImageDestinationFinalize(dest)
        return data as Data
    }

    static func grayPNG(width: Int, height: Int, pixels: [UInt8]) -> Data {
        var copy = pixels
        guard let ctx = CGContext(data: &copy, width: width, height: height, bitsPerComponent: 8, bytesPerRow: width, space: CGColorSpaceCreateDeviceGray(), bitmapInfo: CGImageAlphaInfo.none.rawValue),
              let image = ctx.makeImage() else { return Data() }
        return png(from: image)
    }

    static func jpegCover(title: String) -> Data {
        render(width: 260, height: 400, jpeg: true) { size in
            fill(CGRect(origin: .zero, size: size), white: 0.18)
            draw(title, in: CGRect(x: 18, y: 160, width: 224, height: 120), size: 22, white: 0.92, bold: true)
        }
    }

    private static func render(width: CGFloat, height: CGFloat, jpeg: Bool = false, paint: (CGSize) -> Void) -> Data {
        let size = CGSize(width: width, height: height)
        #if canImport(UIKit)
        let renderer = UIGraphicsImageRenderer(size: size)
        let image = renderer.image { _ in paint(size) }
        return jpeg ? (image.jpegData(compressionQuality: 0.82) ?? Data()) : (image.pngData() ?? Data())
        #else
        let image = NSImage(size: size)
        image.lockFocus()
        paint(size)
        image.unlockFocus()
        guard let tiff = image.tiffRepresentation, let rep = NSBitmapImageRep(data: tiff) else { return Data() }
        if jpeg { return rep.representation(using: .jpeg, properties: [.compressionFactor: 0.82]) ?? Data() }
        return rep.representation(using: .png, properties: [:]) ?? Data()
        #endif
    }

    private static func fill(_ rect: CGRect, white: CGFloat) {
        #if canImport(UIKit)
        UIColor(white: white, alpha: 1).setFill()
        UIRectFill(rect)
        #else
        NSColor(white: white, alpha: 1).setFill()
        rect.fill()
        #endif
    }

    private static func draw(_ text: String, in rect: CGRect, size: CGFloat, white: CGFloat, bold: Bool) {
        #if canImport(UIKit)
        let font = bold ? UIFont.systemFont(ofSize: size, weight: .semibold) : UIFont.systemFont(ofSize: size)
        (text as NSString).draw(in: rect, withAttributes: [.font: font, .foregroundColor: UIColor(white: white, alpha: 1)])
        #else
        let font = bold ? NSFont.systemFont(ofSize: size, weight: .semibold) : NSFont.systemFont(ofSize: size)
        (text as NSString).draw(in: rect, withAttributes: [.font: font, .foregroundColor: NSColor(white: white, alpha: 1)])
        #endif
    }
}
