// Pruebas del núcleo con el backend sin pantalla. Uso: w2n_tests [motor de JS]
// Las pruebas de rechazo usan solo programas inofensivos y archivos señuelo dentro de la carpeta temporal:
// si un control de permisos falla, la prueba falla sin causar daño.
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif
#include "../core/app.h"
#include "../core/headless.h"
#include "../core/pack.h"
using namespace w2n; namespace fs = std::filesystem;
static fs::path self; static int bad = 0, total = 0; static std::string engine = "quickjs";
#define CHECK(c) do { total++; if (!(c)) { bad++; std::cout << "✗ " << __LINE__ << ": " #c "\n"; } } while (0)
template <class A, class B> static void eqf(const A& a, const B& b, int line) { total++; if (!(a == b)) { bad++; std::cout << "✗ " << line << ": \"" << a << "\" != \"" << b << "\"\n"; } }
#define EQ(a, b) eqf(a, b, __LINE__)
struct T {
    fs::path base, dir; HeadlessBackend be; std::unique_ptr<Engine> e; AppConfig cfg;
    static inline float fs0 = 0; static Env env() { Env v; v.width = 400; v.height = 300; if (fs0) v.systemFontSize = fs0; return v; }
    T(std::map<std::string, std::string> files, std::string perms = "") : be(env()) {
        static int n = 0; base = fs::temp_directory_path() / ("w2n_test_" + std::to_string(getpid()) + "_" + std::to_string(n++)); dir = base / "app"; fs::create_directories(dir); std::ofstream(base / "senuelo.txt") << "secreto"; be.dir = (base / "data").string(); be.quiet = !getenv("VER");
        files["w2n.json"] = "{\"name\":\"T\",\"permissions\":[" + perms + "],\"js\":\"" + engine + "\"}"; for (auto& f : files) { fs::create_directories((dir / f.first).parent_path()); std::ofstream(dir / f.first, std::ios::binary) << f.second; }
        std::string err; if (!openApp(dir.string(), "", cfg, err)) std::cout << err << "\n"; e = std::make_unique<Engine>(be, cfg.res, cfg.manifest); e->virtualClock = true; e->load(cfg.page); e->flush();
    }
    ~T() { e.reset(); std::error_code ec; fs::remove_all(base, ec); }  // solo la carpeta temporal que creó esta prueba
    std::string js(const std::string& c) { std::string o; e->eval("globalThis.__r = String((() => {" + c + "})()); document.documentElement.setAttribute('data-r', __r)", o); return o.empty() ? e->doc.root->attrOr("data-r") : "ERR " + o; }
    Node* q(const std::string& id) { Node* r = nullptr; Document::each(e->doc.root, [&](Node* n) { if (n->attrOr("id") == id) r = n; }); return r; }
    ViewId view(const std::string& id) { e->flush(); Node* n = q(id); return n ? e->viewId(n) : 0; }
    void click(const std::string& id) {
        ViewId v = view(id); float x = 1, y = 1; uint32_t n = q(id)->id;
        if (!v) for (auto& w : be.views) if (w.second.kind == ViewKind::Text) for (float a = 1; a < w.second.frame.w && !v; a += 4) for (float b = 1; b < w.second.frame.h && !v; b += 4) { int r = be.hitText(w.first, a, b); if (r >= 0 && w.second.text.runs[r].node == n) { v = w.first; x = a; y = b; } }  // elemento inline: es un rango de un texto
        e->onPointer("down", v, x, y, x, y, 0); e->onPointer("up", v, x, y, x, y, 0); auto b = be.views.find(v); if (b != be.views.end() && b->second.kind == ViewKind::Button) e->onAction(v, Action::Click, "", 0); e->flush();  // el clic de un botón lo envía el control nativo
    }
    void frame(double t) { be.frame = false; e->onFrame(t); }
    void timers(double upto) { for (;;) { int k = -1; for (size_t i = 0; i < be.timers.size(); i++) if (be.timers[i].first <= upto && (k < 0 || be.timers[i].first < be.timers[k].first)) k = (int)i; if (k < 0) break; auto t = be.timers[k]; be.timers.erase(be.timers.begin() + k); be.clock = t.first; e->onTimer(t.second); } be.clock = upto; e->flush(); }
    bool wait() { for (int i = 0; i < 300 && !be.woken; i++) std::this_thread::sleep_for(std::chrono::milliseconds(10)); bool w = be.woken; be.woken = false; e->onWake(); e->flush(); return w; }
};
static void dom() {
    T t({{"index.html", "<body><div id=a class='x y'><p id=p>Hola <b id=b>mundo</b></p></div><ul id=u></ul><input id=i value=uno><select id=s><option value=1>A<option value=2 selected>B</select><form id=f><input name=n value=v><input type=checkbox name=c checked><button id=go>Ir</button></form></body>"}}, "");
    EQ(t.js("return document.getElementById('a').textContent"), "Hola mundo"); EQ(t.js("return document.querySelector('.x > p b').id"), "b"); EQ(t.js("return document.querySelectorAll('#a *').length"), "2");
    EQ(t.js("const u=document.querySelector('#u'); for (let k=0;k<3;k++){const l=document.createElement('li');l.textContent='n'+k;u.append(l)} return u.innerHTML"), "<li>n0</li><li>n1</li><li>n2</li>");
    EQ(t.js("const u=document.querySelector('#u'); u.insertBefore(u.lastChild,u.firstChild); u.children[1].remove(); return u.textContent"), "n2n1");
    EQ(t.js("const a=document.getElementById('a'); a.classList.toggle('x'); a.classList.add('z'); a.dataset.fooBar='1'; return a.className+a.getAttribute('data-foo-bar')+a.dataset.fooBar"), "y z11");
    EQ(t.js("const a=document.getElementById('a'); a.style.backgroundColor='red'; a.style.setProperty('--k','3px'); return a.getAttribute('style')+'|'+a.style.backgroundColor+'|'+getComputedStyle(a).backgroundColor"), "background-color: red; --k: 3px;|red|rgb(255, 0, 0)");
    EQ(t.js("const p=document.getElementById('p'); p.innerHTML='<i>a</i>&lt;b'; return p.innerHTML+p.childNodes.length"), "<i>a</i>&lt;b2"); EQ(t.js("return document.getElementById('i').value+document.getElementById('s').value+document.getElementById('s').selectedIndex"), "uno21");
    EQ(t.js("const s=document.getElementById('s'); s.value='1'; return s.selectedIndex+s.options[0].text"), "0A"); EQ(t.js("return [...new FormData(document.getElementById('f'))].join(';')"), "n,v;c,on");
    EQ(t.js("const c=document.getElementById('a').cloneNode(true); return c.isConnected+c.outerHTML.slice(0,4)"), "false<div"); EQ(t.js("return document.getElementById('b')===null"), "true"); EQ(t.js("const e=document.getElementById('u'); return e.closest('body')===document.body && document.body.contains(e)"), "true");
    EQ(t.js("try{document.querySelector('a[')}catch(e){return e instanceof Error}"), "true"); EQ(t.js("const f=document.createDocumentFragment(); f.append('x',document.createElement('hr')); document.getElementById('u').replaceChildren(f); return document.getElementById('u').innerHTML"), "x<hr>");
    EQ(t.js("return 'ñandú 🐈 '+document.createTextNode('ñ🐈').data.length"), "ñandú 🐈 3"); EQ(t.js("const d=document.createElement('div'); d.innerHTML='<p>1</p>'; const p=d.firstChild; d.innerHTML=''; return p.textContent+(p.parentNode===null)"), "1true");
}
static void events() {
    T t({{"index.html", "<style>button{appearance:none}#h:hover{width:77px}</style><body><div id=o><div id=m style='height:30px'>x</div></div><button id=b style='width:50px;height:20px'>b</button><input id=i><input type=checkbox id=c><label id=l for=c>l</label><a id=k href='dos.html'>x</a><div id=h style='height:10px'></div><form id=f><button id=s style='width:51px'>s</button></form><details id=d><summary id=y>r</summary><p id=z>z</p></details><script>var log=[];for(const [i,t] of [['o','click'],['m','click'],['b','click'],['i','input'],['i','change'],['c','change'],['f','submit']])document.getElementById(i).addEventListener(t,e=>log.push(i+t+(e.target.id)));document.getElementById('o').addEventListener('click',()=>log.push('cap'),true)</script>"}, {"dos.html", "<title>Dos</title><p>dos</p>"}}, "");
    t.click("m"); EQ(t.js("return log.splice(0).join()"), "cap,mclickm,oclickm"); t.click("b"); EQ(t.js("return log.splice(0).join()"), "bclickb"); ViewId i = t.view("i"); t.e->onAction(i, Action::Input, "hola", 0); t.e->onAction(i, Action::Change, "", 0); EQ(t.js("return log.splice(0).join()+document.getElementById('i').value"), "iinputi,ichangeihola");
    t.e->flush(); int calls = t.be.calls; t.e->invalidate(); t.e->flush(); EQ(t.be.calls, calls);  // sin cambios reales no hay llamadas al backend
    t.click("l"); EQ(t.js("return log.splice(0).join()+document.getElementById('c').checked"), "cchangectrue"); t.click("s"); EQ(t.js("return log.splice(0).join()"), "fsubmitf"); ViewId h = t.view("h"); t.e->onPointer("move", h, 1, 1, 1, 1, 0); t.e->flush(); EQ(t.e->boxOf(t.q("h"))->w, 77.f); t.e->onPointer("leave", 0, 0, 0, 0, 0, 0); t.e->flush(); CHECK(t.e->boxOf(t.q("h"))->w > 77);
    CHECK(!t.e->boxOf(t.q("z"))); t.click("y"); CHECK(t.e->boxOf(t.q("z"))); EQ(t.js("const m=document.getElementById('m');m.onclick=e=>{e.stopPropagation();log.push('on')};m.click();return log.splice(0).join()"), "cap,mclickm,on");
    {  // overflow: hidden se desplaza desde JS sin vista de scroll, y una caja sin overflow no se desplaza
        T h({{"index.html", "<body style='margin:0'><div id=o style='width:100px;height:50px;overflow:hidden'><div id=k style='width:300px;height:200px'></div></div><div id=v style='width:100px;height:50px'><div style='width:300px;height:9px'></div></div><script>n=0;o=document.getElementById('o');o.addEventListener('scroll',()=>n++)</script>"}}, "");
        ViewId k = h.view("k"); EQ(h.js("o.scrollLeft=40;o.scrollTop=20;o.scrollTop=30;v=document.getElementById('v');v.scrollLeft=9;return [o.scrollLeft,o.scrollTop,v.scrollLeft,document.getElementById('k').getBoundingClientRect().left,n]"), "40,30,0,-40,0"); EQ(h.be.views.at(k).frame.x, -40.f); EQ(h.be.views.at(k).frame.y, -30.f); EQ(h.be.notes.size(), (size_t)0);
        h.wait(); EQ(h.js("return n"), "1"); h.js("document.getElementById('k').style.height='60px'"); h.e->flush(); EQ(h.js("return [o.scrollLeft,o.scrollTop]"), "40,10"); EQ(h.be.views.at(k).frame.y, -10.f); EQ(h.view("k"), k);
    }
    {  // el tema de un control sin texto sale del fondo que tiene debajo, y cambia con él
        T d({{"index.html", "<style>body{background:#111}#c{background:linear-gradient(#fff,#eee)}#t{background:rgba(255,255,255,.1)}</style><input id=a type=checkbox><div id=c><input id=b type=checkbox></div><div id=t><input id=e type=range></div><script></script>"}}, "");
        auto dk = [&](const char* i) { return d.be.views.at(d.view(i)).control.dark; }; EQ(dk("a"), true); EQ(dk("b"), false); EQ(dk("e"), true); d.js("document.body.style.background='white'"); EQ(dk("a"), false);
    }
#ifdef W2N_CAIRO
    {  // el fondo de body pasa a la ventana y se coloca en la caja de html; colores de Chromium
        T a({{"index.html", "<style>body{margin:20px;height:60px;background:radial-gradient(red,blue)}</style><body><i></i></body>"}}, ""); a.e->flush(); EQ(a.be.surfaces.size(), (size_t)1);
        if (!a.be.surfaces.empty()) if (auto s = a.be.surfaces.begin()->second) { auto px = [&](int x, int y) { uint8_t p[4]; s->read(x, y, 1, 1, p); return std::array<int, 3>{p[0], p[1], p[2]}; }; auto near = [&](int x, int y, std::array<int, 3> c) { auto p = px(x, y); for (int i = 0; i < 3; i++) if (std::abs(p[i] - c[i]) > 2) return false; return true; }; EQ(s->w, 400); EQ(s->h, 300); CHECK(near(200, 50, {253, 0, 1})); CHECK(near(3, 3, {11, 0, 244})); CHECK(near(200, 150, {253, 0, 1})); CHECK(near(300, 260, {156, 0, 98})); }
    }
#endif
    {  // paradas con el alfa multiplicado
        std::vector<std::pair<float, Rgba>> st{{0, {0, 0, 0, 0}}, {.5f, {1, 0, 0, 1}}, {1, {0, 0, 0, 0}}}; premultipliedStops(st); EQ(st.size(), (size_t)3); CHECK(st[0].second.r == 1 && st[0].second.a == 0 && st[2].second.r == 1 && st[2].second.a == 0);
    }
    {  // touch-action se hereda hasta el primer contenedor con scroll
        T a({{"index.html", "<body style='touch-action:none'><div id=o style='height:9px'></div><div style='overflow-x:auto'><div id=i style='height:9px'></div></div><div style='overflow:auto;touch-action:pan-y'><div id=y style='height:9px'></div></div><script></script>"}}, "");
        EQ(a.e->touchMode(a.view("o")), 1); EQ(a.e->touchMode(a.view("i")), 0); EQ(a.e->touchMode(a.view("y")), 2);
    }
    {  // foco por clic y «change» solo si el texto cambió
        T f({{"index.html", "<style>button{appearance:none}</style><input id=i value=a><div id=m style='height:30px'>x</div><button id=b style='width:50px;height:20px'>b</button><script>log=[];for(const k of ['focus','blur','change'])document.addEventListener(k,e=>log.push(k+(e.target.id||'')),true)</script>"}}, ""); ViewId i = f.view("i"), m = f.view("m"); auto L = [&] { return f.js("return log.splice(0).join()+'|'+(document.activeElement&&document.activeElement.id)"); };
        f.e->onAction(i, Action::Focus, "", 0); EQ(L(), "focusi|i"); f.click("m"); EQ(L(), "bluri|"); f.e->onAction(i, Action::Focus, "", 0); f.e->onAction(i, Action::Input, "ab", 0); L(); f.click("b"); EQ(L(), "changei,bluri,focusb|b"); f.e->onAction(i, Action::Change, "", 0); EQ(L(), "|b");
        f.e->onAction(i, Action::Focus, "", 0); L(); PointerInfo p; p.id = 2; p.kind = 1; f.e->onPointer("down", m, 1, 1, 1, 1, 0, p); EQ(L(), "|i"); f.e->onPointer("cancel", m, 1, 1, 1, 1, 0, p); EQ(L(), "|i"); f.e->onPointer("down", m, 1, 1, 1, 1, 0, p); f.e->onPointer("up", m, 1, 1, 1, 1, 0, p); EQ(L(), "bluri|");
    }
    t.js("document.getElementById('k').click()"); CHECK(t.wait()); EQ(t.be.title, "Dos"); EQ(t.js("return typeof log"), "undefined"); t.js("history.back()"); t.wait(); EQ(t.js("return typeof log"), "object");
}
static void timing() {
    T t({{"index.html", "<style>#a{width:100px;height:10px;transition:width 100ms linear}#a.g{width:200px}#b{animation:k 1s linear infinite;height:5px}@keyframes k{from{opacity:0;transform:translateX(0)}to{opacity:1;transform:translateX(100px)}}</style><div id=a></div><div id=b></div><script>var n=0,p=[];setTimeout(()=>n+=1,50);const iv=setInterval(()=>{if(++n>4)clearInterval(iv)},10);Promise.resolve().then(()=>p.push('micro'));requestAnimationFrame(t=>p.push('raf'));setTimeout(async()=>{await null;p.push('async')},1)</script>"}}, "");
    EQ(t.js("return p.join()"), "micro"); t.frame(1000); t.timers(500); EQ(t.js("return n+p.join()"), "6micro,raf,async"); t.js("document.getElementById('a').className='g'"); t.frame(2000); EQ(t.e->boxOf(t.q("a"))->w, 100.f); CHECK(t.be.frame); t.frame(2050); CHECK(std::fabs(t.e->boxOf(t.q("a"))->w - 150) < .5); t.frame(2200); EQ(t.e->boxOf(t.q("a"))->w, 200.f);
    int c = t.be.calls; t.frame(2250); EQ(t.be.calls, c + 1);  // un fotograma de opacity y transform solo cambia el estilo de una vista
    ViewId b = t.view("b"); float o = t.be.views[b].style.opacity, x = t.be.views[b].style.transform[4]; CHECK(std::fabs(o * 100 - x) < .01 && x > 0);
}
static void nesting() {
    T t({{"index.html", "<style>p{width:50px;&:hover{color:red;b{width:1px}} height:20px}@layer a{p{min-width:60px}}</style><p id=p>x</p>"}}, ""); EQ(t.e->boxOf(t.q("p"))->h, 20.f); EQ(t.e->boxOf(t.q("p"))->w, 60.f); EQ(t.e->warnings().size(), 0u); t.e->onPointer("move", t.view("p"), 1, 1, 1, 1, 0); t.e->flush(); EQ((int)t.q("p")->style->color.r, 255);
}
static void native() {
    T t({{"index.html", "<button id=n>Aceptar</button><button id=c style='appearance:none;background:red;border-radius:8px;padding:4px'>Rojo</button><button id=r style='background:red'>Auto</button><table id=t><tr><th>A<th>B<tr><td>1<td>2</table><table id=u><tr><td colspan=2>1</table><table id=w style='appearance:none'><tr><td>1</table><p id=p>Uno <b>dos</b> <a href='https://x.y'>tres</a></p><h1 id=h>T</h1><input type=password id=q placeholder=clave><progress id=g value=.5></progress><input type=range id=e min=0 max=10 value=3>"}}, "");
    auto kind = [&](const char* i) { ViewId k = t.view(i); return k ? (int)t.be.views[k].kind : -1; }; EQ(kind("n"), (int)ViewKind::Button); CHECK(t.be.views[t.view("n")].control.native); CHECK(!t.be.views[t.view("c")].control.native); EQ((int)t.be.views[t.view("c")].style.background.r, 255); EQ(t.be.views[t.view("c")].style.radius[0], 8.f); CHECK(!t.be.views[t.view("r")].control.native); EQ(t.be.views[t.view("r")].style.borderWidth[0], 2.f);  // background sin appearance: como en los navegadores
    EQ(kind("t"), (int)ViewKind::Table); EQ(t.be.views[t.view("t")].table.header.size(), 2u); EQ(kind("u"), (int)ViewKind::Container); EQ(kind("w"), (int)ViewKind::Container); CHECK(!t.e->warnings().empty());
    const TextContent* tx = nullptr; for (auto& v : t.be.views) if (v.second.kind == ViewKind::Text && v.second.text.runs.size() == 4) tx = &v.second.text; CHECK(tx); if (tx) { EQ(tx->runs[1].text, "dos"); EQ(tx->runs[1].weight, 700); CHECK(tx->runs[3].color == Color::system(SysColor::Link)); } EQ(t.be.views[t.view("q")].control.type, "password"); EQ(t.be.views[t.view("e")].control.value, 3.f);
}
static void perms() {
    T t({{"index.html", "<script>var r=[];const go=(f)=>f().then(v=>r.push(String(v)),e=>r.push('E:'+e.message.slice(0,24)))</script>"}, {"dato.json", "{\"a\":1}"}}, "\"fs.read\",\"fs.write\",\"process:echo\",\"process:cat\",\"clipboard\",\"dialog\""); std::string decoy = (t.base / "senuelo.txt").generic_string();
#ifdef _WIN32  // Windows no trae echo ni cat como programas: esta misma prueba hace ese papel
    for (auto n : {"echo.exe", "cat.exe"}) fs::copy_file(self, t.base / n, fs::copy_options::overwrite_existing); _putenv_s("PATH", t.base.string().c_str());
#endif
    t.js("go(()=>w2n.fs.writeText('a/b.txt','ñ1').then(()=>w2n.fs.readText('a/b.txt')))"); EQ(t.js("return r.splice(0).join()"), "ñ1");
    { std::error_code le; fs::create_directory_symlink(t.base / "data", t.base / "enlazada", le); if (!le) { std::string d = t.be.dir; t.be.dir = (t.base / "enlazada").string(); t.js("go(()=>w2n.fs.writeText('c/d.txt','2').then(()=>w2n.fs.readText('c/d.txt')))"); EQ(t.js("return r.splice(0).join()"), "2"); t.be.dir = d; } }  // la carpeta de datos puede ser un enlace
    t.js("go(()=>w2n.fs.readText('" + decoy + "'));go(()=>w2n.fs.readText('../senuelo.txt'));go(()=>w2n.fs.writeText('../otro.txt','x'))"); EQ(t.js("return r.splice(0).join('|')"), "E:ruta fuera de los permis|E:ruta fuera de los permis|E:ruta fuera de los permis"); CHECK(!fs::exists(t.base / "otro.txt"));
    t.js("go(()=>w2n.dialog.open().then(p=>w2n.fs.readText(p)))"); EQ(t.be.dialogs.size(), 1u); t.e->onDialog(t.be.dialogs[0].token, {decoy}); EQ(t.js("return r.splice(0).join()"), "secreto");  // elegir el archivo da acceso
    t.js("go(()=>w2n.process.run('echo',['$HOME; ls','b c']).then(o=>o.stdout.trim()+o.code));"); CHECK(t.wait()); EQ(t.js("return r.splice(0).join()"), "$HOME; ls b c0"); t.js("go(()=>w2n.process.run('cat',[],{input:'x'.repeat(300000)}).then(o=>o.stdout.length))"); CHECK(t.wait()); EQ(t.js("return r.splice(0).join()"), "300000");
    EQ(t.js("w2n.process.run('true').catch(e=>r.push(e.message.slice(0,9)));return 1"), "1"); EQ(t.js("return r.splice(0).join()"), "programa "); EQ(t.js("w2n.notify('x').catch(e=>r.push(e.message.slice(0,7)));return 1"), "1"); EQ(t.js("return r.splice(0).join()"), "permiso");
    t.js("w2n.clipboard.write('hola')"); EQ(t.be.clipboard, "hola"); EQ(t.js("localStorage.setItem('k','v=1');localStorage.z='2';return localStorage.getItem('k')+localStorage.length+localStorage.nada"), "v=12undefined"); t.js("go(()=>fetch('dato.json').then(x=>x.json()).then(j=>j.a));go(()=>fetch('https://x.y'))"); EQ(t.js("return r.splice(0).sort().join()"), "1,E:permiso denegado: agrega");
    Blob b; CHECK(!t.cfg.res->read("../senuelo.txt", b)); std::error_code ec; fs::create_symlink(decoy, t.dir / "enlace", ec); CHECK(!t.cfg.res->read("enlace", b)); EQ(resolvePath("a/b.html", "../../../c.css"), "c.css"); Manifest m; std::string err; CHECK(!m.parse("{\"permissions\":[\"todo\"]}", err)); CHECK(!m.parse("{", err));
}
static void pack() {
    std::string css = "@media (prefers-color-scheme:dark){#a{color:white}}#a{padding:calc(1px + 2%);width:min(50%,120px);background:linear-gradient(45deg,red,rgb(0 0 255/.5))}.sinuso{color:red}#g{display:grid;grid-template-columns:repeat(auto-fill,minmax(80px,1fr)) [f];gap:3px}#a:hover{opacity:.5}@keyframes z{to{opacity:0}}";
    std::map<std::string, std::string> f = {{"index.html", "<link rel=stylesheet href=e.css><div id=a>Hola <b>ñ</b></div><div id=g><p>1<p>2</div><img src=i.png>"}, {"e.css", css}, {"i.png", std::string("\x89PNG\r\n\x1a\n\0\0\0\rIHDR\0\0\0\x05\0\0\0\x07\x08\x06\0\0\0", 29)}};
    for (int js = 0; js < 2; js++) {
        if (js) f["index.html"] += "<script>document.getElementById('a').classList.add('sinuso')</script>"; T t(f, ""); std::string out, err; Pack::Stats st; std::vector<std::string> w; Env ev = T::env(); CHECK(Pack::build({t.dir.string()}, {}, t.cfg.manifest, t.cfg.res->text("w2n.json"), ev, out, st, w, err)); EQ(err, ""); EQ(st.dropped, js ? 0u : 1u);
        auto mem = std::make_shared<std::string>(out); Blob b{(const uint8_t*)mem->data(), mem->size(), mem}; AppConfig c; CHECK(openAppMemory(b, c, err)); HeadlessBackend be(ev); be.dir = t.be.dir; be.quiet = true; Engine e(be, c.res, c.manifest); e.load("index.html"); CHECK(e.usedPrecomputed); e.flush();
        std::vector<Rect> A, B; for (auto* k : {&t.be, &be}) for (auto& v : k->views) (k == &be ? B : A).push_back(v.second.frame); CHECK(A == B && !A.empty()); std::vector<Color> ca, cb; for (auto* k : {&t.be, &be}) for (auto& v : k->views) for (auto& r : v.second.text.runs) (k == &be ? cb : ca).push_back(r.color); CHECK(ca == cb); bool grad = false; for (auto& v : be.views) grad |= !v.second.style.gradient.empty(); CHECK(grad);
        ev.dark = true; HeadlessBackend be2(ev); be2.quiet = true; be2.dir = t.be.dir; Engine e2(be2, c.res, c.manifest); e2.load("index.html"); CHECK(!e2.usedPrecomputed); e2.flush(); bool white = false; for (auto& v : be2.views) for (auto& r : v.second.text.runs) white |= r.color == Color::rgba(255, 255, 255); CHECK(white || js);
        // Un archivo dañado da un error, nunca un fallo de memoria.
        uint32_t s = 7; for (int i = 0; i < 400; i++) { auto m2 = std::make_shared<std::string>(out); for (int k = 0; k < 1 + i % 5; k++) { s = s * 1103515245 + 12345; (*m2)[(s >> 8) % m2->size()] = (char)(s >> 16); } if (i % 7 == 0) m2->resize(s % m2->size()); AppConfig c3; std::string er; if (openAppMemory({(const uint8_t*)m2->data(), m2->size(), m2}, c3, er)) { HeadlessBackend b3(T::env()); b3.quiet = true; b3.dir = t.be.dir; Engine e3(b3, c3.res, c3.manifest); e3.runScripts = false; e3.load("index.html"); e3.flush(); } } CHECK(true);
    }
}
static void rem() {  // el texto sin CSS usa el tamaño del sistema (13 en macOS); rem mide 16 px salvo que el autor lo cambie
    T::fs0 = 13; auto m = [](std::string css) { T t({{"index.html", "<style>" + css + "</style><p id=a>x</p><p id=b style='font-size:1rem;width:2rem'>x</p>"}}); return t.js("const f=i=>getComputedStyle(document.getElementById(i));return [f('a').fontSize,f('b').fontSize,f('b').width].join()"); };
    EQ(m(""), "13px,16px,32px"); EQ(m("html{font-size:62.5%}"), "10px,10px,20px"); EQ(m("html{font-size:13px}"), "13px,13px,26px"); EQ(m(":root{font:1.25em serif}"), "20px,20px,40px"); EQ(m("body{font-size:20px}"), "20px,16px,32px"); T::fs0 = 0;
}
static void modules() {
    if (engine == "jsc") return; T t({{"index.html", "<script type=module src=js/a.mjs></script>"}, {"js/a.mjs", "import {x} from './lib/b.mjs'; import d from '../c.mjs'; globalThis.v = x + d;"}, {"js/lib/b.mjs", "export const x = 4"}, {"c.mjs", "export default 38"}}, ""); EQ(t.js("return v"), "42");
}
static void leak() {
    T t({{"index.html", "<div id=a></div>"}}, ""); size_t n = t.e->doc.size(); t.js("const a=document.getElementById('a');for(let i=0;i<2000;i++)a.innerHTML='<p><b>'+i+'</b></p>'"); CHECK(t.e->doc.size() < n + 20);  // los nodos sin referencias se liberan
    t.js("globalThis.k=document.createElement('p');for(let i=0;i<50;i++){const d=document.createElement('div');d.append(document.createElement('i'));document.body.append(d);d.remove()}"); EQ(t.js("return k.tagName"), "P"); t.js("for(let i=0;i<300;i++)document.getElementById('a').append(Object.assign(document.createElement('p'),{textContent:i}))"); t.e->flush(); CHECK(t.be.views.size() > 600); t.js("document.getElementById('a').textContent=''"); t.e->flush(); CHECK(t.be.views.size() < 8);
}
static void flexText() {  // los textos seguidos de un flex forman un solo elemento, aunque sean varios nodos (React los separa así)
    T t({{"index.html", "<div id=f style='display:flex;flex-direction:column;font:10px/20px monospace;width:300px'></div><div id=g style='display:flex;white-space:pre'> <b>x</b> </div>"}}, "");
    t.js("const f=document.getElementById('f');for(const x of ['0.0','s',' / ','38.3','s'])f.append(x)"); EQ(t.js("return document.getElementById('f').offsetHeight"), "20"); CHECK(t.e->boxOf(t.q("f"))->kids.size() == 1); CHECK(t.e->boxOf(t.q("g"))->kids.size() == 1);
    t.js("const f=document.getElementById('f');f.insertBefore(document.createElement('b'),f.childNodes[2])"); t.e->flush(); CHECK(t.e->boxOf(t.q("f"))->kids.size() == 3);
}
static void passThrough() {  // el resaltado que va encima de un <textarea> no puede quedarse con el toque
    T t({{"index.html", "<div id=a style='pointer-events:none'>x</div><div id=b>y</div>"}}, ""); t.e->flush();
    auto sel = [&](const char* i) { auto& v = t.be.views.at(t.view(i)); return (v.kids.empty() ? v : t.be.views.at(v.kids[0])).text.selectable; }; EQ(sel("a"), false); EQ(sel("b"), true);
}
static void buttonText() {  // como en el navegador, el texto de un botón no se selecciona (y así Android puede recortarlo con «…»)
    T t({{"index.html", "<button id=a style='background:red'>x</button><button id=b style='background:red;user-select:text'>y</button>"}}, ""); t.e->flush();
    auto sel = [&](const char* i) { auto& v = t.be.views.at(t.view(i)); return (v.kids.empty() ? v : t.be.views.at(v.kids[0])).text.selectable; }; EQ(sel("a"), false); EQ(sel("b"), true);
}
static void textareaLines() {  // el textarea recibe el line-height: el cursor debe seguir los renglones de la capa que lo resalta
    T t({{"index.html", "<textarea id=a style='font-size:14px;line-height:1.5'>x</textarea><textarea id=b>y</textarea>"}}, ""); t.e->flush();
    EQ(t.be.views.at(t.view("a")).control.lineHeight, 21.0f); EQ(t.be.views.at(t.view("b")).control.lineHeight, 0.0f);
}
static void percentInFlexItem() {  // un alto propio es definido: sus hijos usan el porcentaje aunque el contenedor flex tenga alto automático
    T t({{"index.html", "<style>body{margin:0}.c{display:flex;flex-direction:column}.k{height:150px}.w{height:100%}</style><div class=c><div class=k><div id=a class=w></div></div></div><div class=c><div><div id=b class=w>x</div></div></div>"}}, ""); t.e->flush();
    EQ(t.be.views.at(t.view("a")).frame.h, 150.0f); CHECK(t.be.views.at(t.view("b")).frame.h > 0);
}
static void outline() {
    T t({{"index.html", "<style>#a{outline:2px solid red}#b{outline:3px solid red}#b{outline:none}</style><p id=a>x</p><p id=b>y</p>"}}, ""); for (auto& w : t.e->warnings()) std::cout << w << "\n"; CHECK(t.e->warnings().empty());
    CHECK(t.q("a")->style->outlineOn && t.q("a")->style->outlineWidth == 2 && t.q("a")->style->outlineColor == Color::rgba(255, 0, 0)); CHECK(!t.q("b")->style->outlineOn);
}
// Los estilos que no cambian se reutilizan. Después de cada cambio al azar, el resultado debe ser igual al de calcular todo de nuevo.
static void styleReuse() {
    // Selectores que miran el atributo style: del propio nodo, de un antecesor y de otros nodos.
    for (std::string extra : {"", "div[style*=green]{padding-top:7px}", "[style*='20px'] .b{text-indent:3px}:is([style*=lime]) i{padding-left:2px}", "[style*=margin]+p{padding-left:5px}div:has(>[style*=green]){text-indent:6px}"}) {
    T t({{"index.html", "<style>" + extra + ":root{--c:red;--n:1px}.a{color:var(--c);font-size:1.5em}.a .b{padding:var(--n) 1em}.b{--n:3px;border:1px solid currentcolor}.b>i{all:inherit}.c{font-size:2rem;opacity:.5}.c+div{margin:inherit;width:50%}.d{--c:blue}.d::before{content:'x';color:var(--c)}[data-k='1']{width:inherit;letter-spacing:.1em}:nth-child(3){font-weight:bold}.e:empty{height:9px}.big{font-size:10px}html.r{font-size:20px}svg.a{fill:var(--c)}</style><div id=r></div>"}}, "");
    t.js("const r=document.getElementById('r');let h='';for(let i=0;i<4;i++){h+='<div class=\"n\"><div class=\"n b\"><i class=n>t<b class=n>u</b></i></div><p class=n></p><svg class=n><rect class=n fill=red /></svg><button class=n>k</button><input class=n></div>'}r.innerHTML=h;globalThis.N=[document.documentElement,...document.querySelectorAll('.n')]"); t.e->flush();
    uint32_t s = 5; auto rnd = [&](int n) { s = s * 1103515245 + 12345; return int((s >> 8) % n); }; const char* cl[] = {"a", "b", "c", "d", "e", "big", "r"}; const char* st[] = {"", "color:green", "font-size:20px", "--c:lime", "margin:4px", "--n:5px;color:inherit", "width:40px;padding:inherit", "display:none"}; int wrong = 0;
    for (int i = 0; i < 300; i++) {
        std::string el = "N[" + std::to_string(rnd(37)) + "]"; int k = rnd(6);
        t.js(k == 0 ? el + ".classList.toggle('" + cl[rnd(7)] + "')" : k == 1 ? el + ".style.cssText='" + st[rnd(8)] + "'" : k == 2 ? el + ".setAttribute('data-k','" + std::to_string(rnd(3)) + "')" : k == 3 ? "const x=" + el + ",y=N[" + std::to_string(1 + rnd(36)) + "];if(x!==N[0]&&!x.contains(y)&&!y.contains(x)&&x.parentNode)x.parentNode.insertBefore(y,x)" : k == 4 ? "const q=" + el + ".firstChild;if(q&&q.nodeType==3)q.data=q.data?'':'z';else if(!q&&" + el + ".tagName=='P')" + el + ".append('w')" : el + ".setAttribute('width','" + std::to_string(rnd(90)) + "')"); t.e->flush();
        std::vector<Style> a; auto all = [&](auto f) { Document::each(t.e->doc.root, [&](Node* n) { if (!n->isText && n->base) f(n); }); }; all([&](Node* n) { a.push_back(*n->base); a.push_back(n->before ? *n->before : Style()); }); all([](Node* n) { n->baseKey.clear(); n->match.reset(); }); t.e->invalidate(); t.e->flush();
        size_t j = 0; all([&](Node* n) { for (const Style& x : {*n->base, n->before ? *n->before : Style()}) { if (j >= a.size()) { wrong++; break; } for (auto& p : props()) wrong += !p.equal(x, a[j]); wrong += (x.custom ? *x.custom : CustomProps()) != (a[j].custom ? *a[j].custom : CustomProps()); j++; } }); wrong += j != a.size();
    }
    CHECK(wrong == 0); if (wrong) std::cout << wrong << " diferencias (" << extra << ")\n";
    }
    T r({{"index.html", "<style>html.r{font-size:20px}#x{font-size:10px}#y{width:2rem}</style><div id=x><div id=y>k</div></div>"}}, ""); r.js("document.documentElement.className='r'"); r.e->flush(); EQ(r.js("return getComputedStyle(document.getElementById('y')).width"), "40px");
}
static void editing() {
    T t({{"index.html", "<body><div id=e contenteditable>uno <b>dos</b></div><p id=p>texto <i>dentro</i></p><input id=i value=abcdef><div id=n contenteditable='false'>x</div>"}}, ""); auto ed = [&] { t.e->flush(); for (auto& w : t.be.views) if (w.second.kind == ViewKind::Editor) return w.first; return ViewId(0); }; auto text = [&](ViewId v) { std::string s; for (auto& r : t.be.views[v].text.runs) s += r.text; return s; };
    ViewId v = ed(); CHECK(v); EQ(text(v), "uno dos"); EQ(t.js("const e=document.getElementById('e'); e.focus(); return document.activeElement===e"), "true"); EQ(t.be.focused, v); t.e->onSelect(v, 7, 7); EQ(t.js("const s=getSelection(); return s.anchorNode.data+s.anchorOffset+s.type"), "dos3Caret");
    t.js("globalThis.ev=[]; for (const n of ['beforeinput','input']) document.addEventListener(n, x => ev.push(n[0]+x.inputType+(x.data||'-')))"); t.e->onEdit(v, 7, 0, "!"); EQ(t.js("return document.getElementById('e').innerHTML+ev.splice(0)"), "uno <b>dos!</b>binsertText!,iinsertText!"); EQ(text(v), "uno dos!"); auto s = t.be.sel[v]; EQ(s.first, 8); EQ(s.second, 8);
    t.e->onEdit(v, 4, 4, "doce"); EQ(t.js("return document.getElementById('e').innerHTML+ev.splice(0)"), "uno <b>doce</b>binsertReplacementTextce,iinsertReplacementTextce");  // solo cambia la parte distinta
    t.e->onEdit(v, 8, 0, "\n"); EQ(text(v), "uno doce\n"); t.e->onEdit(v, 9, 0, "ñ"); EQ(t.js("return document.getElementById('e').innerHTML"), "uno <b>doce</b><div><b>ñ</b></div>");
    t.js("ev.length=0; document.getElementById('e').onbeforeinput=e=>e.preventDefault()"); t.e->onEdit(v, 0, 1, ""); EQ(text(v), "uno doce\nñ"); EQ(t.js("document.getElementById('e').onbeforeinput=null; return document.getElementById('e').textContent"), "uno doceñ");
    t.js("const e=document.getElementById('e'); e.innerHTML='abc'; const r=document.createRange(); r.setStart(e.firstChild,0); r.setEnd(e.firstChild,2); getSelection().removeAllRanges(); getSelection().addRange(r)"); v = ed(); s = t.be.sel[v]; EQ(s.first, 0); EQ(s.second, 2); EQ(t.js("return [document.activeElement.id,getSelection().toString(),document.queryCommandState('bold')]"), "e,ab,false"); t.e->onKey("keydown", "b", t.be.env.platform == Platform::MacOS ? 8 : 2); EQ(t.js("return document.getElementById('e').innerHTML"), "<b>ab</b>c");
    ViewId f = t.view("i"); t.js("document.getElementById('i').setSelectionRange(1,4)"); s = t.be.sel[f]; EQ(s.first, 1); EQ(s.second, 4); t.e->onSelect(f, 2, 3); EQ(t.js("const i=document.getElementById('i'); return i.selectionStart+','+i.selectionEnd"), "2,3");
    ViewId p = t.view("p"); for (auto k : t.be.views[p].kids) if (t.be.views[k].kind == ViewKind::Text) p = k; for (auto& w : t.be.views) if (w.second.kind == ViewKind::Text && text(w.first) == "texto dentro") p = w.first; t.e->onSelect(p, 6, 9); EQ(t.js("return String(getSelection())"), "den"); EQ(t.js("return document.getElementById('n').isContentEditable"), "false");
}
static void shadowAndFrames() {
    T t({{"index.html", "<body><style>p{color:red}</style><x-a id=x><p id=in>luz</p></x-a><iframe id=f src=h.html style='width:100px;height:50px'></iframe><script>customElements.define('x-a',class extends HTMLElement{constructor(){super();this.attachShadow({mode:'open'}).innerHTML='<style>p{color:blue}:host{display:block}</style><p id=s>sombra</p><slot></slot>'}});addEventListener('message',e=>globalThis.got=JSON.stringify(e.data))</script>"}, {"h.html", "<button id=b onclick=\"parent.postMessage({toque:1},'*')\">B</button>"}}, "");
    EQ(t.js("const x=document.getElementById('x'); return getComputedStyle(x.shadowRoot.getElementById('s')).color+getComputedStyle(document.getElementById('in')).color+document.querySelectorAll('p').length"), "rgb(0, 0, 255)rgb(255, 0, 0)1"); EQ(t.js("return document.getElementById('in').assignedSlot.localName"), "slot");
    for (int i = 0; i < 5; i++) { t.e->onWake(); t.e->flush(); } ViewId b = 0; for (auto& w : t.be.views) if (w.second.kind == ViewKind::Button) b = w.first; CHECK(b >= (1u << 26)); t.e->onPointer("down", b, 1, 1, 1, 1, 0); t.e->onPointer("up", b, 1, 1, 1, 1, 0); t.e->onAction(b, Action::Click, "", 0); for (int i = 0; i < 5; i++) { t.e->onWake(); t.timers(t.be.clock + 10); } EQ(t.js("return globalThis.got"), "{\"toque\":1}"); t.js("document.getElementById('f').remove()"); t.e->flush(); CHECK(!t.be.views.count(b));
}
int main(int c, char** v) {
    self = fs::absolute(v[0]); std::string me = self.stem().string();
    if (me == "echo") { for (int i = 1; i < c; i++) std::cout << (i > 1 ? " " : "") << v[i]; std::cout << "\n"; return 0; }
    if (me == "cat") { std::cout << std::cin.rdbuf(); return 0; }
    if (c > 1) engine = v[1]; dom(); editing(); shadowAndFrames(); events(); timing(); nesting(); native(); perms(); pack(); rem(); modules(); leak(); flexText(); passThrough(); percentInFlexItem(); buttonText(); textareaLines(); outline(); styleReuse(); std::cout << engine << ": " << total - bad << "/" << total << " comprobaciones correctas\n"; return bad != 0; }
