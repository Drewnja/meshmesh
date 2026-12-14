// Standalone AppKit viewer for screen_bridge's loopback HTTP API.
import AppKit

let args = CommandLine.arguments
func option(_ name: String, _ fallback: String) -> String {
    guard let i = args.firstIndex(of: name), i + 1 < args.count else { return fallback }
    return args[i + 1]
}
let port = option("--port", "8765")
let title = option("--title", "T5")
let dump = option("--dump-png", "")
let windowDump = option("--dump-window", "")
let selftest = args.contains("--selftest")
let requiredFrames = Int(option("--frames", "2")) ?? 2

class Panel: NSView, NSTextInputClient {
    var marked = NSAttributedString(string: "")
    func hasMarkedText() -> Bool { marked.length > 0 }
    func markedRange() -> NSRange { hasMarkedText() ? NSRange(location:0,length:marked.length) : NSRange(location:NSNotFound,length:0) }
    func selectedRange() -> NSRange { NSRange(location:0,length:0) }
    func setMarkedText(_ string: Any, selectedRange: NSRange, replacementRange: NSRange) {
        marked = (string as? NSAttributedString) ?? NSAttributedString(string:string as? String ?? "")
    }
    func unmarkText() { marked=NSAttributedString(string: "") }
    func validAttributesForMarkedText() -> [NSAttributedString.Key] { [] }
    func attributedSubstring(forProposedRange range: NSRange, actualRange: NSRangePointer?) -> NSAttributedString? { nil }
    func characterIndex(for point: NSPoint) -> Int { 0 }
    func firstRect(forCharacterRange range: NSRange, actualRange: NSRangePointer?) -> NSRect {
        window?.convertToScreen(convert(NSRect(x:0,y:bounds.height-30,width:1,height:20),to:nil)) ?? .zero
    }
    func insertText(_ value: Any, replacementRange: NSRange) { insertText(value) }
    var image: NSImage?
    var down: (NSPoint, TimeInterval)?
    override var acceptsFirstResponder: Bool { true }
    override var isFlipped: Bool { true }
    var turns = 0
    var displaySize: NSSize {
        turns % 2 == 0 ? NSSize(width:960,height:540) : NSSize(width:540,height:960)
    }
    // Rotate the physical panel around its centre. Use the same transform for input.
    var panelTransform: CGAffineTransform {
        let scale = min(bounds.width / displaySize.width, bounds.height / displaySize.height)
        return CGAffineTransform(translationX: bounds.midX, y: bounds.midY)
            .rotated(by: CGFloat(turns) * .pi / 2)
            .scaledBy(x: scale, y: scale)
            .translatedBy(x: -480, y: -270)
    }
    override func draw(_ dirtyRect: NSRect) {
        NSColor.darkGray.setFill(); bounds.fill()
        guard let context = NSGraphicsContext.current else { return }
        context.saveGraphicsState()
        defer { context.restoreGraphicsState() }
        context.imageInterpolation = .none
        context.cgContext.concatenate(panelTransform)
        image?.draw(in: NSRect(x:0,y:0,width:960,height:540), from: .zero, operation: .copy,
                    fraction: 1, respectFlipped: true, hints: nil)
    }
    func point(_ event: NSEvent) -> NSPoint? {
        let p = convert(event.locationInWindow, from: nil).applying(panelTransform.inverted())
        return NSRect(x:0,y:0,width:960,height:540).contains(p) ? p : nil
    }
    override func mouseDown(with event: NSEvent) {
        window?.makeFirstResponder(self)
        if let p = point(event) { down = (p, event.timestamp) }
    }
    override func mouseUp(with event: NSEvent) {
        defer { down = nil }
        guard let (p, time) = down, let end = point(event) else { return }
        let dx = end.x-p.x, dy = end.y-p.y
        if max(abs(dx),abs(dy)) >= 30 {
            viewer.command("swipe \(abs(dx)>abs(dy) ? (dx>0 ? "r":"l") : (dy>0 ? "d":"u"))")
        } else {
            viewer.command("\(event.timestamp-time >= 0.6 ? "hold":"tap") \(Int(p.x)) \(Int(p.y))")
        }
    }
    override func keyDown(with event: NSEvent) {
        let keys: [UInt16:String] = [36:"OK",76:"OK",51:"DEL",117:"DEL",53:"BACK",123:"LEFT",124:"RIGHT",125:"DOWN",126:"UP"]
        if hasMarkedText() { interpretKeyEvents([event]); return }
        if let key = keys[event.keyCode] { viewer.command("key \(key)") }
        else { interpretKeyEvents([event]) }
    }
    // NSResponder's text interpretation honors the selected macOS input source.
    override func insertText(_ value: Any) {
        unmarkText()
        let s = (value as? NSAttributedString)?.string ?? (value as? String ?? "")
        for part in s.components(separatedBy: .newlines) where !part.isEmpty { viewer.command("text \(part)") }
    }
}

class Viewer: NSObject, NSApplicationDelegate {
    let panel = Panel(frame: NSRect(x:0,y:0,width:960,height:540))
    var window: NSWindow!
    var modeControl: NSSegmentedControl!
    let io = DispatchQueue(label:"meshmesh.viewer.http")
    var raw = false, busy = false, lastSeq = -1, count = 0, stage = 0
    var baseline = Data(), latestPNG = Data(), started = Date()
    var timer: Timer?
    func request(_ path: String, _ body: String? = nil) -> Data? {
        var r = URLRequest(url: URL(string:"http://127.0.0.1:\(port)\(path)")!, timeoutInterval:2)
        if let body = body { r.httpMethod="POST"; r.httpBody=body.data(using:.utf8) }
        let semaphore = DispatchSemaphore(value:0)
        // Completion runs on URLSession's delegate queue, never on the AppKit thread.
        final class Result: @unchecked Sendable { var data: Data? }
        let result = Result()
        URLSession.shared.dataTask(with:r) { data,response,error in
            if error == nil, (response as? HTTPURLResponse)?.statusCode == 200 { result.data=data }
            semaphore.signal()
        }.resume()
        semaphore.wait()
        return result.data
    }
    func command(_ line: String) {
        guard line.utf8.count <= 1000, !line.contains("\n"), !line.contains("\r") else { return }
        io.async { _ = self.request("/api/cmd",line) }
    }
    func applicationDidFinishLaunching(_ notification: Notification) {
        NSApp.setActivationPolicy(.regular)
        let menu = NSMenu(), appItem = NSMenuItem(), viewItem = NSMenuItem(), inputItem = NSMenuItem()
        menu.addItem(appItem); menu.addItem(viewItem); menu.addItem(inputItem)
        let appMenu=NSMenu(); appItem.submenu=appMenu
        appMenu.addItem(withTitle:"Quit",action:#selector(NSApplication.terminate(_:)),keyEquivalent:"q")
        let viewMenu=NSMenu(title:"View"); viewItem.submenu=viewMenu
        for (label,key,tag) in [("0.5×","-",50),("1×","0",100),("2×","+",200),("Toggle raw / panel","r",0)] {
            let item=viewMenu.addItem(withTitle:label,action:#selector(viewAction(_:)),keyEquivalent:key); item.target=self; item.tag=tag
        }
        for (label,key,step) in [("Rotate left","[",-1),("Rotate right","]",1)] {
            let item=viewMenu.addItem(withTitle:label,action:#selector(rotatePanel(_:)),keyEquivalent:key)
            item.target=self; item.tag=step
        }
        let inputMenu=NSMenu(title:"Input"); inputItem.submenu=inputMenu
        for (label,key,wire) in [("BOOT / Back","b","BOOT"),("BOOT hold / Home","h","BOOTHOLD"),("Side / Lock","l","SIDE"),("Side hold","k","SIDEHOLD")] {
            let item=inputMenu.addItem(withTitle:label,action:#selector(inputAction(_:)),keyEquivalent:key); item.target=self; item.representedObject=wire
        }
        NSApp.mainMenu=menu
        let content=NSView(frame:NSRect(x:0,y:0,width:960,height:630))
        let footer=NSVisualEffectView()
        footer.material = .sidebar; footer.blendingMode = .withinWindow; footer.state = .active
        let actions=NSStackView(); actions.orientation = .horizontal; actions.spacing=8
        for (label,symbol,wire,tip) in [
            ("Back","chevron.left","BOOT","BOOT short · Esc / ⌘B"),
            ("Home","house","BOOTHOLD","BOOT hold · ⌘H"),
            ("Lock","lock","SIDE","Side key short · ⌘L"),
            ("Side hold","hand.point.up.left","SIDEHOLD","Side key hold · ⌘K")] {
            let button=NSButton(title:label,target:self,action:#selector(buttonInput(_:)))
            button.bezelStyle = .rounded; button.identifier=NSUserInterfaceItemIdentifier(wire)
            button.image=NSImage(systemSymbolName:symbol,accessibilityDescription:label)
            button.imagePosition = .imageLeading; button.toolTip=tip
            actions.addArrangedSubview(button)
        }
        modeControl=NSSegmentedControl(labels:["Panel","Raw"],trackingMode:.selectOne,target:self,action:#selector(selectMode(_:)))
        modeControl.selectedSegment=0; modeControl.toolTip="Image source · ⌘R"
        let zoom=NSSegmentedControl(labels:["½×","1×","2×"],trackingMode:.momentary,target:self,action:#selector(selectZoom(_:)))
        zoom.toolTip="Window scale · ⌘− / ⌘0 / ⌘+"
        let display=NSStackView(views:[modeControl,zoom]); display.orientation = .horizontal; display.spacing=16
        let controls=NSStackView(views:[actions,display]); controls.orientation = .vertical; controls.spacing=8
        for view in [panel,footer,controls] { view.translatesAutoresizingMaskIntoConstraints=false }
        content.addSubview(panel); content.addSubview(footer); footer.addSubview(controls)
        NSLayoutConstraint.activate([
            panel.topAnchor.constraint(equalTo:content.topAnchor),panel.leadingAnchor.constraint(equalTo:content.leadingAnchor),
            panel.trailingAnchor.constraint(equalTo:content.trailingAnchor),panel.bottomAnchor.constraint(equalTo:footer.topAnchor),
            footer.leadingAnchor.constraint(equalTo:content.leadingAnchor),footer.trailingAnchor.constraint(equalTo:content.trailingAnchor),
            footer.bottomAnchor.constraint(equalTo:content.bottomAnchor),footer.heightAnchor.constraint(equalToConstant:90),
            controls.centerXAnchor.constraint(equalTo:footer.centerXAnchor),controls.centerYAnchor.constraint(equalTo:footer.centerYAnchor)
        ])
        window=NSWindow(contentRect:content.frame,styleMask:[.titled,.closable,.miniaturizable,.resizable],backing:.buffered,defer:false)
        window.title=title; window.contentView=content
        window.minSize=NSSize(width:480,height:382); window.center(); window.makeKeyAndOrderFront(nil)
        window.makeFirstResponder(panel); NSApp.activate(ignoringOtherApps:true)
        timer=Timer.scheduledTimer(withTimeInterval:0.15,repeats:true) { _ in self.poll() }
    }
    var requestedScale: CGFloat = 1
    func resizePanel(_ scale: CGFloat) {
        requestedScale = scale
        let size = panel.displaySize
        let available = window.screen?.visibleFrame ?? window.frame
        let maxContent = window.contentRect(forFrameRect: available)
        window.setContentSize(NSSize(width:min(maxContent.width,max(480,size.width*scale)),
                                     height:min(maxContent.height,size.height*scale+90)))
        window.setFrame(window.constrainFrameRect(window.frame, to: window.screen), display:true)
    }
    var portrait = false
    @objc func rotatePanel(_ item: NSMenuItem) { rotate(by: item.tag) }
    func rotate(by step: Int) {
        panel.down = nil
        panel.turns = (panel.turns + step + 4) % 4
        resizePanel(requestedScale)
        panel.needsDisplay = true
        window.makeFirstResponder(panel)
    }
    @objc func viewAction(_ item: NSMenuItem) {
        if item.tag == 0 { raw.toggle(); modeControl.selectedSegment = raw ? 1:0; lastSeq = -1 }
        else { let s=CGFloat(item.tag)/100; resizePanel(s) }
    }
    @objc func buttonInput(_ button: NSButton) {
        if let key=button.identifier?.rawValue { command("key \(key)") }
        window.makeFirstResponder(panel)
    }
    @objc func selectMode(_ control: NSSegmentedControl) {
        raw=control.selectedSegment == 1; lastSeq = -1; window.makeFirstResponder(panel)
    }
    @objc func selectZoom(_ control: NSSegmentedControl) {
        let scale: [CGFloat] = [0.5,1,2]
        let s=scale[max(0,control.selectedSegment)]
        resizePanel(s); window.makeFirstResponder(panel)
    }
    @objc func inputAction(_ item: NSMenuItem) { command("key \(item.representedObject as! String)") }
    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { true }
    func poll() {
        if selftest && Date().timeIntervalSince(started)>120 { fputs("viewer selftest timed out\n",stderr); exit(1) }
        guard !busy else { return }; busy=true
        let mode = raw ? "raw":"panel", previousSeq = lastSeq
        io.async {
            let data=self.request("/api/state")
            let state=data.flatMap { try? JSONSerialization.jsonObject(with:$0) as? [String:Any] }
            let seq=state?["seq"] as? Int ?? -1
            let png = seq != previousSeq ? self.request("/frame.png?mode=\(mode)") : nil
            DispatchQueue.main.async {
                self.busy=false
                guard mode == (self.raw ? "raw":"panel") else { return }
                guard let state=state, state["ok"] as? Bool == true, seq >= 0 else {
                    self.lastSeq = -1; self.window.title="\(title) · reconnecting"; return
                }
                self.window.title=String(format:"%@ · %@ · frame %d · %.2f fps",title,mode,seq,state["fps"] as? Double ?? 0)
                // UART metadata can follow the image. Apply it even if no pixels changed.
                if let ui=state["ui"] as? [String:Any], let portrait=ui["t5_portrait"] as? Bool,
                   portrait != self.portrait {
                    self.portrait = portrait
                    self.rotate(by: portrait ? -1 : 1)
                }
                if let png=png, let image=NSImage(data:png) {
                    self.panel.image=image; self.panel.needsDisplay=true; self.lastSeq=seq; self.count+=1
                    if selftest { self.latestPNG=png }
                }
                if selftest && !self.latestPNG.isEmpty && self.lastSeq == seq {
                    self.test(state,self.latestPNG)
                }
            }
        }
    }
    func test(_ state: [String:Any], _ png: Data) {
        let page=state["page"] as? String ?? ""
        if stage == 0 && !page.isEmpty {
            if page == "role" { command("key OK") }
            command("key BOOTHOLD"); stage=1
        } else if stage == 1 && page == "home" {
            let ui = state["ui"] as? [String:Any]
            baseline=png
            if portrait { command(ui?["t5_alternative"] as? Bool == true ? "tap 419 128" : "tap 39 162") }
            else { command(ui?["t5_alternative"] as? Bool == true ? "tap 720 135" : "tap 150 500") }
            stage=2
        } else if stage == 2 && page == "threads" && png != baseline && count >= requiredFrames {
            do {
                if !windowDump.isEmpty, let content=window.contentView,
                   let bitmap=content.bitmapImageRepForCachingDisplay(in:content.bounds) {
                    content.cacheDisplay(in:content.bounds,to:bitmap)
                    if let data=bitmap.representation(using:.png,properties:[:]) {
                        try data.write(to:URL(fileURLWithPath:windowDump),options:.atomic)
                    }
                }
                if !dump.isEmpty { try png.write(to:URL(fileURLWithPath:dump),options:.atomic) }
                print("viewer selftest OK: \(count) frames, Chats tap changed frame, seq \(lastSeq)"); exit(0)
            } catch { fputs("\(error)\n",stderr); exit(1) }
        }
    }
}
let viewer=Viewer()
let app=NSApplication.shared
app.delegate=viewer
app.run()
