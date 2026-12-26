import XCTest
// Mismo recorrido que conduce.py, para el simulador de iOS. Variables: APP, APP_ID, PASOS, OUT.
final class Recorrido: XCTestCase {
    func testRecorrido() throws {
        let env = ProcessInfo.processInfo.environment
        let name = env["APP"]!, out = env["OUT"]!
        let all = try JSONSerialization.jsonObject(with: Data(contentsOf: URL(fileURLWithPath: env["PASOS"]!))) as! [String: [[String]]]
        var lines: [String] = []
        func say(_ s: String) {
            print("[ios/\(name)] \(s)")
            lines.append(s)
            try? lines.joined(separator: "\n").write(toFile: out + "/pasos.log", atomically: true, encoding: .utf8)
        }
        func shot(_ file: String) {
            try? XCUIScreen.main.screenshot().pngRepresentation.write(to: URL(fileURLWithPath: out + "/" + file))
        }
        continueAfterFailure = true
        let app = XCUIApplication(bundleIdentifier: env["APP_ID"]!)
        app.launch()
        sleep(name == "web" ? 40 : 10)
        if app.state != .runningForeground { say("CRASH: la app se cerró al abrir"); shot("00_abrir.png"); XCTFail("crash"); return }
        shot("00_abrir.png")
        say("abierta")
        for (i, step) in (all[name] ?? []).enumerated() {
            let n = i + 1, kind = step[0], value = step[1]
            if kind == "click" {
                // «A|B» prueba A y luego B, como conduce.py.
                var found: XCUIElement? = nil
                let tries = value.components(separatedBy: "|").flatMap { v in
                    [NSPredicate(format: "label ==[c] %@ OR value ==[c] %@", v, v), NSPredicate(format: "label CONTAINS[c] %@ OR value CONTAINS[c] %@", v, v)]
                }
                for p in tries where found == nil {
                    found = app.descendants(matching: .any).matching(p).allElementsBoundByIndex
                        .filter { !$0.frame.isEmpty }
                        .min { $0.frame.width * $0.frame.height < $1.frame.width * $1.frame.height }
                }
                if let e = found {
                    // Fuera de la pantalla: se arrastra la fila o la página hasta verlo, como haría una persona.
                    let win = app.frame
                    for _ in 0..<5 where !win.contains(CGPoint(x: e.frame.midX, y: e.frame.midY)) {
                        let f = e.frame, x = f.midX > win.maxX ? 0.85 : f.midX < 0 ? 0.15 : 0.5, y = f.midY > win.maxY ? 0.8 : f.midY < 0 ? 0.2 : min(0.95, max(0.05, f.midY / win.height))
                        let a = app.coordinate(withNormalizedOffset: CGVector(dx: x, dy: y)), b = app.coordinate(withNormalizedOffset: CGVector(dx: f.midX > win.maxX || f.midX < 0 ? 1 - x : x, dy: f.midY > win.maxY || f.midY < 0 ? 1 - y : y))
                        a.press(forDuration: 0.05, thenDragTo: b)
                        sleep(1)
                    }
                    say("paso \(n): toque en «\(value)» \(e.frame)")
                    e.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: 0.5)).tap()
                } else {
                    say("paso \(n): NO ENCONTRADO «\(value)»")
                    XCTFail("no encontrado: \(value)")
                }
            } else if app.keyboards.count > 0 {
                app.typeText(value)
                say("paso \(n): texto «\(value)»")
            } else {
                say("paso \(n): sin teclado, no se pudo escribir «\(value)»")
                XCTFail("sin teclado")
            }
            sleep(3)
            shot(String(format: "%02d_%@.png", n, kind))
            if app.state != .runningForeground { say("CRASH: la app se cerró en el paso \(n)"); XCTFail("crash"); return }
        }
        try? app.debugDescription.write(toFile: out + "/textos.txt", atomically: true, encoding: .utf8)
    }
}
