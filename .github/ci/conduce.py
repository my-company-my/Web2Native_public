"""Abre una app empaquetada, sigue pasos.json y guarda capturas. Uso: conduce.py <windows|macos|android|chromium> <app>"""
import json, os, re, subprocess, sys, time, traceback

HERE = os.path.dirname(os.path.abspath(__file__))
PLAT, APP = sys.argv[1], sys.argv[2]
OUT = os.path.abspath(os.path.join("out", APP))
os.makedirs(OUT, exist_ok=True)
STEPS = json.load(open(os.path.join("build", "pasos.json"), encoding="utf-8")).get(APP, [])
# El nombre y el id salen del mismo w2n.json que usó el empaquetado.
MANIFEST = json.load(open(os.path.join("build", "apps", APP, "w2n.json"), encoding="utf-8"))
NAME, ID = MANIFEST["name"], MANIFEST["id"]
report = open(os.path.join(OUT, "pasos.log"), "w", encoding="utf-8")


def stack():
    """La pila que la app escribió al caer (Windows)."""
    try:
        t = open(os.path.join(OUT, "app.log"), encoding="utf-8", errors="replace").read()
    except OSError:
        return
    i = t.find("error: fallo 0x")
    if i >= 0:
        say(t[i:i + 6000])


def say(text):
    print(f"[{PLAT}/{APP}] {text}", flush=True)
    report.write(text + "\n")
    report.flush()


def run(*cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace", **kw)


def pick(elements, label):
    """elements: [(texto, x, y, ancho, alto)]. Prefiere el texto exacto y luego el elemento más pequeño.
    «A|B» prueba A y luego B (la app puede salir en otro idioma: issue #8)."""
    if "|" in label:
        return next(filter(None, (pick(elements, l) for l in label.split("|"))), None)
    want = label.strip().casefold()
    visible = [e for e in elements if e[1] >= 0 and e[2] >= 0 and e[3] > 0 and e[4] > 0 and e[0]]
    exact = [e for e in visible if e[0].strip().casefold() == want]
    part = [e for e in visible if want in e[0].casefold()]
    found = exact or part
    return min(found, key=lambda e: e[3] * e[4]) if found else None


class Desktop:
    def start(self, exe):
        self.log = open(os.path.join(OUT, "app.log"), "wb")
        self.proc = subprocess.Popen([exe], stdout=self.log, stderr=subprocess.STDOUT, creationflags=0x04000000 if os.name == "nt" else 0)  # CREATE_DEFAULT_ERROR_MODE: git-bash apaga los informes de error y los hijos lo heredan

    def alive(self):
        return self.proc.poll() is None

    def stop(self):
        if self.alive():
            self.proc.kill()
        else:
            say(f"SALIDA: la app terminó con código {self.proc.returncode}")


class Windows(Desktop):
    def open(self):
        self.start(os.path.abspath(os.path.join("dist", APP, NAME, NAME + ".exe")))

    def window(self):
        from pywinauto import Desktop as D
        wins = D(backend="uia").windows(process=self.proc.pid)
        if not wins:
            raise RuntimeError("la app no tiene ventana")
        return max(wins, key=lambda w: w.rectangle().width() * w.rectangle().height())

    def focus(self):
        w = self.window()
        try:
            w.maximize()
            w.set_focus()
        except Exception as ex:
            say(f"no se pudo enfocar: {ex}")

    def elements(self):
        out = []
        for c in self.window().descendants():
            r = c.rectangle()
            out.append((c.window_text() or c.element_info.name or "", r.left, r.top, r.width(), r.height()))
        return out

    def click(self, x, y):
        # Como una persona: el ratón se mueve, se detiene, pulsa y suelta.
        import ctypes
        from ctypes import wintypes
        u = ctypes.windll.user32
        x, y = int(x), int(y)
        for k in range(10, -1, -1):
            u.SetCursorPos(x - k * 3, y - k)
            u.mouse_event(1, 0, 0, 0, 0)
            time.sleep(0.03)
        time.sleep(0.3)
        p = wintypes.POINT()
        u.GetCursorPos(ctypes.byref(p))
        u.WindowFromPoint.restype = u.GetForegroundWindow.restype = wintypes.HWND
        u.WindowFromPoint.argtypes = [wintypes.POINT]

        def who(h):
            name, pid = ctypes.create_unicode_buffer(200), wintypes.DWORD()
            u.GetClassNameW(wintypes.HWND(h), name, 200)
            u.GetWindowThreadProcessId(wintypes.HWND(h), ctypes.byref(pid))
            return f"{name.value} (pid {pid.value})"
        say(f"ratón en ({p.x}, {p.y}), debajo: {who(u.WindowFromPoint(p))}, delante: {who(u.GetForegroundWindow())}, app: pid {self.proc.pid}")
        u.mouse_event(2, 0, 0, 0, 0)
        time.sleep(0.1)
        u.mouse_event(4, 0, 0, 0, 0)

    def type(self, text):
        from pywinauto import keyboard
        keyboard.send_keys(text, with_spaces=True)

    def shot(self, path):
        from PIL import ImageGrab
        ImageGrab.grab().save(path)


class MacOS(Desktop):
    def open(self):
        self.start(os.path.abspath(os.path.join("dist", APP, NAME + ".app", "Contents", "MacOS", NAME)))

    def focus(self):
        r = run("osascript", "-e", f'tell application "System Events" to set frontmost of (first process whose unix id is {self.proc.pid}) to true', timeout=60)
        if r.returncode:
            say(f"no se pudo enfocar: {r.stderr.strip()}")

    def elements(self):
        r = run("build/ax", str(self.proc.pid), timeout=60)
        if r.returncode:
            raise RuntimeError("accesibilidad: " + r.stderr.strip())
        return [tuple(e) for e in json.loads(r.stdout)]

    def click(self, x, y):
        r = run("cliclick", f"c:{int(x)},{int(y)}")
        if r.returncode or r.stderr.strip():
            say(f"cliclick: {r.stderr.strip()}")

    def type(self, text):
        run("cliclick", f"t:{text}")

    def shot(self, path):
        run("screencapture", "-x", path)


class Android:
    def adb(self, *a, **kw):
        return run("adb", *a, **kw)

    def open(self):
        apk = os.path.join("dist", APP, NAME + "-android", "app", "build", "outputs", "apk", "debug", "app-debug.apk")
        r = self.adb("install", "-r", apk)
        if r.returncode:
            raise RuntimeError("no se instaló: " + r.stderr)
        self.adb("logcat", "-c")
        self.adb("shell", "monkey", "-p", ID, "-c", "android.intent.category.LAUNCHER", "1")

    def focus(self):
        pass

    def dialogs(self):
        """Cierra los avisos «isn't responding» del emulador con «Wait» y los anota."""
        for _ in range(3):
            try:
                els = self.elements()
            except Exception:
                return
            title = next((e[0] for e in els if "responding" in e[0]), None)
            wait = pick(els, "Wait")
            if not title or not wait:
                return
            say(f"AVISO del sistema: {title}")
            self.click(wait[1] + wait[3] / 2, wait[2] + wait[4] / 2)
            time.sleep(8)

    def alive(self):
        return bool(self.adb("shell", "pidof", ID).stdout.strip())

    def screen(self):
        """Píxeles sin la barra de estado (su reloj cambia)."""
        raw = subprocess.run(["adb", "exec-out", "screencap"], capture_output=True).stdout
        return raw[16 + 150 * 1080 * 4:]

    def settle(self, least=8, most=45):
        """Espera a que la pantalla deje de cambiar. Con animación continua llega al máximo."""
        start = time.time()
        time.sleep(least)
        last = self.screen()
        while time.time() - start < most:
            time.sleep(4)
            now = self.screen()
            if now == last:
                return
            last = now
        say(f"la pantalla seguía cambiando a los {most} s")

    # Gestos para buscar lo que está fuera de la pantalla: barra superior a un lado y la página arriba o abajo.
    swipes = [("barra a la izquierda", (950, 212, 150, 212)), ("barra a la izquierda", (950, 212, 150, 212)),
              ("barra a la derecha", (150, 212, 950, 212)), ("barra a la derecha", (150, 212, 950, 212)),
              ("página hacia arriba", (540, 500, 540, 1900)), ("página hacia arriba", (540, 500, 540, 1900)),
              ("página hacia abajo", (540, 1900, 540, 700))]

    def swipe(self, xy):
        self.adb("shell", "input", "swipe", *map(str, xy), "500")
        time.sleep(4)

    def elements(self, *mode):
        self.adb("shell", "rm", "-f", "/sdcard/ui.xml")
        r = self.adb("shell", "uiautomator", "dump", *mode, "/sdcard/ui.xml", timeout=120)
        xml = self.adb("shell", "cat", "/sdcard/ui.xml").stdout
        if "<hierarchy" not in xml:
            raise RuntimeError("uiautomator no pudo leer la pantalla: " + (r.stdout + r.stderr).strip())
        import xml.etree.ElementTree as ET
        out = []
        for n in ET.fromstring(xml[xml.index("<?xml") if "<?xml" in xml else 0:]).iter("node"):
            x1, y1, x2, y2 = map(int, re.findall(r"-?\d+", n.get("bounds")))
            for t in (n.get("text"), n.get("content-desc")):
                if t:
                    out.append((t, x1, y1, x2 - x1, y2 - y1))
        return out

    def click(self, x, y):
        self.adb("shell", "input", "tap", str(int(x)), str(int(y)))

    def type(self, text):
        self.adb("shell", "input", "text", text.replace(" ", "%s"))
        time.sleep(3)
        if "mInputShown=true" in self.adb("shell", "dumpsys", "input_method").stdout:
            self.adb("shell", "input", "keyevent", "4")  # cierra el teclado, que tapa la app

    def shot(self, path):
        with open(path, "wb") as f:
            subprocess.run(["adb", "exec-out", "screencap", "-p"], stdout=f)

    def stop(self):
        log = self.adb("logcat", "-d", "-v", "brief").stdout
        open(os.path.join(OUT, "app.log"), "w", encoding="utf-8").write(log)
        self.adb("shell", "am", "force-stop", ID)


class Chromium:
    """Referencia: los mismos pasos en un navegador."""

    def open(self):
        import functools, http.server, threading
        from playwright.sync_api import sync_playwright
        main = MANIFEST["main"]
        root = os.path.abspath(os.path.join("build", "apps", APP))
        if main.endswith(".jsx"):
            root, main = os.path.join(root, ".w2n", "app"), "w2n-main.html"
        handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=root)
        handler.log_message = lambda *a: None
        self.srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
        threading.Thread(target=self.srv.serve_forever, daemon=True).start()
        self.pw = sync_playwright().start()
        self.browser = self.pw.chromium.launch(args=["--use-gl=angle", "--use-angle=swiftshader", "--enable-unsafe-swiftshader"])
        self.page = self.browser.new_page(viewport=MANIFEST["window"])
        self.log = open(os.path.join(OUT, "app.log"), "w", encoding="utf-8")
        self.page.on("console", lambda m: self.log.write(m.text + "\n"))
        self.page.on("pageerror", lambda e: self.log.write("ERROR " + e.message + "\n"))
        self.page.goto(f"http://127.0.0.1:{self.srv.server_port}/{main}")

    def focus(self):
        pass

    def alive(self):
        return True

    def elements(self):
        return [tuple(e) for e in self.page.evaluate("""() => [...document.querySelectorAll('body *')].map(e => {
            const own = [...e.childNodes].filter(n => n.nodeType === 3).map(n => n.textContent).join('').trim();
            const t = own || e.value || (e.matches('button,[role=button]') ? e.textContent.trim() : '');
            const r = e.getBoundingClientRect(); return [String(t || ''), r.x, r.y, r.width, r.height]; })""")]

    def click(self, x, y):
        self.page.mouse.click(x, y)

    def type(self, text):
        self.page.keyboard.type(text)

    def shot(self, path):
        self.page.screenshot(path=path)

    def stop(self):
        self.browser.close()
        self.pw.stop()


def find(drv, label, saved):
    """Busca en la pantalla actual. Si no se puede leer (animación continua), usa la última lectura buena."""
    try:
        els = drv.elements()
        saved[:] = els
    except Exception as ex:
        e = pick(saved, label)
        if not e:
            raise
        say(f"no se pudo leer la pantalla ({ex}); se usa la posición guardada")
        return e
    e = pick(els, label)
    if not e and PLAT == "android":
        # uiautomator salta los hijos de una vista de tamaño 0, aunque se vean. Con --compressed los padres sin contenido no cuentan, igual que en TalkBack.
        try:
            e = pick(drv.elements("--compressed"), label)
        except Exception:
            pass
    for name, xy in getattr(drv, "swipes", []):
        if e:
            break
        drv.swipe(xy)
        try:
            els = drv.elements()
        except Exception:
            break
        saved[:] = els
        e = pick(els, label)
        if e:
            say(f"«{label}» apareció tras mover: {name}")
    return e


def main():
    drv = {"windows": Windows, "macos": MacOS, "android": Android, "chromium": Chromium}[PLAT]()
    bad = 0
    drv.open()
    time.sleep(40 if APP in ("web", "aot") else 10)
    try:
        if not drv.alive():
            say("CRASH: la app se cerró al abrir")
            stack()
            return 1
        drv.focus()
        time.sleep(2)
        getattr(drv, "dialogs", lambda: None)()
        drv.shot(os.path.join(OUT, "00_abrir.png"))
        say("abierta")
        saved = []
        for i, (kind, value) in enumerate(STEPS, 1):
            try:
                getattr(drv, "dialogs", lambda: None)()
                if kind == "click":
                    e = find(drv, value, saved)
                    if not e:
                        say(f"paso {i}: NO ENCONTRADO «{value}»")
                        bad += 1
                    else:
                        drv.click(e[1] + e[3] / 2, e[2] + e[4] / 2)
                        say(f"paso {i}: clic en «{value}» {e[1:]}")
                else:
                    drv.type(value)
                    say(f"paso {i}: texto «{value}»")
            except Exception as ex:
                say(f"paso {i}: ERROR {ex}")
                bad += 1
            getattr(drv, "settle", lambda: time.sleep(3))()
            drv.shot(os.path.join(OUT, f"{i:02d}_{kind}.png"))
            if not drv.alive():
                say(f"CRASH: la app se cerró en el paso {i}")
                stack()
                return 1
        try:
            names = [e[0] for e in drv.elements() if e[0]]
            open(os.path.join(OUT, "textos.txt"), "w", encoding="utf-8").write("\n".join(names))
        except Exception as ex:
            say(f"no se pudo leer el árbol final: {ex}")
    except Exception:
        say(traceback.format_exc())
        bad += 1
    finally:
        drv.stop()
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
