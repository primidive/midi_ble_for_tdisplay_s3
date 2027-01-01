// Render an HTML file to a paginated PDF with WebKit.
// usage: render <in.html> <out.pdf> <paper w pt> <paper h pt> <margin top> <margin side> <margin bottom>
import AppKit
import WebKit

let a = CommandLine.arguments
let inURL = URL(fileURLWithPath: a[1]), outURL = URL(fileURLWithPath: a[2])
let pw = Double(a[3])!, ph = Double(a[4])!
let mt = Double(a[5])!, ms = Double(a[6])!, mb = Double(a[7])!

final class Loader: NSObject, WKNavigationDelegate {
    let web: WKWebView
    let window: NSWindow
    init(_ w: WKWebView, _ win: NSWindow) { web = w; window = win }
    func webView(_ webView: WKWebView, didFinish navigation: WKNavigation!) {
        DispatchQueue.main.asyncAfter(deadline: .now() + 1.0) { self.printPDF() }
    }
    func printPDF() {
        let info = NSPrintInfo()
        info.paperSize = NSSize(width: pw, height: ph)
        info.topMargin = mt; info.bottomMargin = mb
        info.leftMargin = ms; info.rightMargin = ms
        info.horizontalPagination = .fit
        info.verticalPagination = .automatic
        info.isHorizontallyCentered = false
        info.isVerticallyCentered = false
        info.jobDisposition = .save
        info.dictionary()[NSPrintInfo.AttributeKey.jobSavingURL] = outURL
        let op = web.printOperation(with: info)
        op.showsPrintPanel = false
        op.showsProgressPanel = false
        op.view?.frame = web.bounds
        op.runModal(for: window, delegate: self, didRun: #selector(done(_:success:context:)), contextInfo: nil)
    }
    @objc func done(_ op: NSPrintOperation, success: Bool, context: UnsafeMutableRawPointer?) {
        print(success ? "written \(outURL.path)" : "print failed")
        exit(success ? 0 : 1)
    }
}

let app = NSApplication.shared
app.setActivationPolicy(.prohibited)
let contentW = pw - 2 * ms
let web = WKWebView(frame: NSRect(x: 0, y: 0, width: contentW, height: 800))
let window = NSWindow(contentRect: web.frame, styleMask: [.borderless], backing: .buffered, defer: false)
window.contentView = web
let loader = Loader(web, window)
web.navigationDelegate = loader
web.loadFileURL(inURL, allowingReadAccessTo: inURL.deletingLastPathComponent())
DispatchQueue.main.asyncAfter(deadline: .now() + 60) { print("timeout"); exit(2) }
app.run()
