const salida = document.getElementById("salida"), decir = x => { salida.textContent = String(x); };
const al = (id, f) => { document.getElementById(id).onclick = async () => { try { decir(await f()); } catch (e) { decir("Error: " + e.message); } }; };
al("abrir", async () => { const p = await w2n.dialog.open({ title: "Elige un texto", extensions: ["txt", "md", "json"] }); return p ? (await w2n.fs.readText(p)).slice(0, 2000) : "Cancelado"; });
al("guardar", async () => { await w2n.fs.writeText("nota.txt", "Guardado: " + new Date().toISOString()); return w2n.fs.readText("nota.txt"); });
al("aviso", async () => { await w2n.notify("Web2Native", "Hola desde JS"); return "Notificación enviada"; });
al("copiar", async () => { await w2n.clipboard.write("Copiado con Web2Native"); return w2n.clipboard.read(); });
al("proceso", async () => { const r = await w2n.process.run("uname", ["-a"]); return r.stdout; });
al("prohibido", () => w2n.process.run("ls", ["/"]));
w2n.menu.set([{ title: "Demo", items: [{ title: "Saludar", key: "s", click: () => decir("Hola desde el menú") }, "-", { title: "Cerrar", click: () => w2n.window.close() }] }]);
