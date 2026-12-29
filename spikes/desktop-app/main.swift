// Spike: the robot walks on the Mac screen, with an icon in the menu bar. It reads the real Claude Code sessions.
import AppKit

let scale = 2.0, size = NSSize(width: Double(BIT_W) * scale, height: Double(BIT_H) * scale)

func picture(_ t: Double, _ mood: Int32, _ dir: Int32) -> CGImage {
    var px = [UInt8](repeating: 0, count: Int(BIT_W * BIT_H) * 4)
    bit_draw(t, mood, dir, &px)
    return CGImage(width: Int(BIT_W), height: Int(BIT_H), bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: Int(BIT_W) * 4,
                   space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.premultipliedLast.rawValue),
                   provider: CGDataProvider(data: Data(px) as CFData)!, decode: nil, shouldInterpolate: false, intent: .defaultIntent)!
}

final class BitView: NSView {
    var image: CGImage?, shift = 0.0  // shift: how far it is past the edge of the screen
    var onPet: () -> Void = {}
    override func draw(_ r: NSRect) {
        guard let image, let c = NSGraphicsContext.current?.cgContext else { return }
        c.interpolationQuality = .none
        c.draw(image, in: bounds.offsetBy(dx: shift, dy: 0))
    }
    override func mouseDown(with e: NSEvent) { onPet() }
}

final class App: NSObject, NSApplicationDelegate {
    let item = NSStatusBar.system.statusItem(withLength: NSStatusItem.variableLength)
    let status = NSMenuItem(title: "Looking for sessions", action: nil, keyEquivalent: "")
    lazy var trip = NSMenuItem(title: "Go to the board", action: #selector(go), keyEquivalent: "")
    let window = NSWindow(contentRect: NSRect(origin: .zero, size: size), styleMask: .borderless, backing: .buffered, defer: false)
    let view = BitView(frame: NSRect(origin: .zero, size: size))
    var x = 200.0, dir = 1.0, happyUntil = 0.0, turnAt = 0.0, walking = true, leaving = false, busy = 0, waiting = 0
    let start = Date()

    func applicationDidFinishLaunching(_ n: Notification) {
        let icon = NSImage(cgImage: picture(1, 4, 0).cropping(to: CGRect(x: 6, y: 16, width: 48, height: 48))!, size: NSSize(width: 20, height: 20))
        item.button?.image = icon
        let menu = NSMenu()
        trip.target = self
        for i in [status, .separator(), trip, .separator(), NSMenuItem(title: "Quit", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")] { menu.addItem(i) }
        item.menu = menu
        window.isOpaque = false; window.backgroundColor = .clear; window.hasShadow = false
        window.level = .floating; window.collectionBehavior = [.canJoinAllSpaces, .stationary]
        window.contentView = view
        view.onPet = { [unowned self] in happyUntil = now + 3 }
        window.orderFrontRegardless()
        Timer.scheduledTimer(withTimeInterval: 1 / 20, repeats: true) { [unowned self] _ in step() }
        Timer.scheduledTimer(withTimeInterval: 3, repeats: true) { [unowned self] _ in look() }
        look()
    }
    var now: Double { -start.timeIntervalSinceNow }

    @objc func go() { leaving.toggle(); trip.title = leaving ? "Come back" : "Go to the board"; dir = leaving ? 1 : -1 }

    func step() {
        guard let area = NSScreen.screens.first?.visibleFrame else { return }
        let edge = area.maxX - size.width
        if !leaving && now > turnAt { turnAt = now + .random(in: 3...8); walking.toggle(); if .random() { dir = -dir } }
        let away = x > edge
        let mood: Int32 = leaving || away ? 0 : now < happyUntil ? 3 : waiting > 0 ? 2 : walking ? 0 : busy > 0 ? 1 : 4
        if mood == 0 { x += dir * (leaving || away ? 7 : 2.5) }
        if x < area.minX { x = area.minX; dir = 1 }
        if !leaving && !away && x > edge - 4 { dir = -1 }
        x = min(x, area.maxX)
        window.setFrameOrigin(NSPoint(x: min(x, edge), y: area.minY - 8))
        view.shift = max(0, x - edge)
        view.image = picture(now, mood, mood == 0 ? Int32(dir) : 0)
        view.needsDisplay = true
    }

    // An app from Finder has no PATH of the user, so a login shell finds claude.
    func look() {
        let p = Process(), out = Pipe()
        p.executableURL = URL(fileURLWithPath: "/bin/zsh"); p.arguments = ["-lc", "claude agents --json"]
        p.standardOutput = out; p.standardError = FileHandle.nullDevice
        DispatchQueue.global().async { [self] in
            guard (try? p.run()) != nil else { return }
            let data = out.fileHandleForReading.readDataToEndOfFile()
            let all = (try? JSONSerialization.jsonObject(with: data)) as? [[String: Any]]
            DispatchQueue.main.async { [self] in
                let count = { (s: String) in all?.filter { $0["status"] as? String == s }.count ?? 0 }
                busy = count("busy"); waiting = count("waiting")
                status.title = all == nil ? "Claude Code not found" : "\(busy) working, \(waiting) waiting"
            }
        }
    }
}

let app = NSApplication.shared
if let n = CommandLine.arguments.firstIndex(of: "--shot") {  // one row of poses, for the README and for a check
    let c = CGContext(data: nil, width: 5 * 120, height: 140, bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    c.interpolationQuality = .none
    for (i, (m, d, t)) in [(0, 1, 1.0), (1, 0, 1.0), (2, 0, 1.4), (3, 0, 1.0), (4, 0, 1.0)].enumerated() {
        c.draw(picture(t, Int32(m), Int32(d)), in: CGRect(x: i * 120, y: 0, width: 120, height: 140))
    }
    try! NSBitmapImageRep(cgImage: c.makeImage()!).representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: CommandLine.arguments[n + 1]))
} else {
    let delegate = App()
    app.delegate = delegate
    app.setActivationPolicy(.accessory)
    app.run()
}
