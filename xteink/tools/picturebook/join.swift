import Foundation
import CoreGraphics
import ImageIO
// join OUT.png A.png B.png ... : two beside each other, on grey
let a = CommandLine.arguments; let f = Array(a[2...]); let W = 1620, rows = (f.count+1)/2, H = rows*490+10
let c = CGContext(data: nil, width: W, height: H, bitsPerComponent: 8, bytesPerRow: W, space: CGColorSpaceCreateDeviceGray(), bitmapInfo: 0)!; c.setFillColor(gray: 0.6, alpha: 1); c.fill(CGRect(x: 0, y: 0, width: W, height: H))
for (i,p) in f.enumerated() { let im = CGImageSourceCreateImageAtIndex(CGImageSourceCreateWithURL(URL(fileURLWithPath: p) as CFURL, nil)!, 0, nil)!; c.draw(im, in: CGRect(x: 5+(i%2)*810, y: H-485-(i/2)*490, width: 800, height: 480)) }
let t = CGImageDestinationCreateWithURL(URL(fileURLWithPath: a[1]) as CFURL, "public.png" as CFString, 1, nil)!; CGImageDestinationAddImage(t, c.makeImage()!, nil); CGImageDestinationFinalize(t)
