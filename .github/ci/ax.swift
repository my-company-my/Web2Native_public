// Lee el árbol de accesibilidad de una app. Uso: ax <pid>. Imprime [[texto, x, y, ancho, alto], …] en JSON.
import ApplicationServices
import Foundation

guard AXIsProcessTrusted() else { FileHandle.standardError.write("ax: sin permiso de accesibilidad\n".data(using: .utf8)!); exit(3) }
let app = AXUIElementCreateApplication(pid_t(CommandLine.arguments[1])!)
AXUIElementSetMessagingTimeout(app, 10)
let names = [kAXTitleAttribute, kAXValueAttribute, kAXDescriptionAttribute, kAXPositionAttribute, kAXSizeAttribute, kAXChildrenAttribute]
var out: [[Any]] = []
func walk(_ e: AXUIElement, _ depth: Int) {
    if depth > 60 || out.count > 5000 { return }
    var r: CFArray?
    guard AXUIElementCopyMultipleAttributeValues(e, names as CFArray, AXCopyMultipleAttributeOptions(), &r) == .success, let v = r as? [AnyObject], v.count == names.count else { return }
    let text = v[0..<3].compactMap { $0 as? String }.first { !$0.isEmpty } ?? ""
    var p = CGPoint.zero, s = CGSize.zero
    if CFGetTypeID(v[3]) == AXValueGetTypeID(), CFGetTypeID(v[4]) == AXValueGetTypeID(),
       AXValueGetValue(v[3] as! AXValue, .cgPoint, &p), AXValueGetValue(v[4] as! AXValue, .cgSize, &s) {
        out.append([text, Double(p.x), Double(p.y), Double(s.width), Double(s.height)])
    }
    for k in (v[5] as? [AXUIElement]) ?? [] { walk(k, depth + 1) }
}
var w: CFTypeRef?
let err = AXUIElementCopyAttributeValue(app, kAXWindowsAttribute as CFString, &w)
guard err == .success, let windows = w as? [AXUIElement] else { FileHandle.standardError.write("ax: no se leyeron las ventanas (\(err.rawValue))\n".data(using: .utf8)!); exit(4) }
for x in windows { walk(x, 0) }
print(String(data: try! JSONSerialization.data(withJSONObject: out), encoding: .utf8)!)
