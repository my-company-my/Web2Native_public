// Lista de tareas. Los datos se guardan con localStorage.
const $ = s => document.querySelector(s);
let tareas = JSON.parse(localStorage.getItem("tareas") ?? "null") ?? [
  { t: "Leer el DOM", ok: true }, { t: "Resolver la cascada", ok: true }, { t: "Dibujar con vistas nativas", ok: false }, { t: "Dormir", ok: false }];
const guardar = () => { localStorage.setItem("tareas", JSON.stringify(tareas)); pintar(); };
function pintar() {
  $("#cuenta").textContent = tareas.filter(x => !x.ok).length;
  $("#lista").replaceChildren(...tareas.map(x => {
    const d = document.createElement("div"); d.className = "tarea" + (x.ok ? " hecha" : "");
    const c = document.createElement("input"); c.type = "checkbox"; c.checked = x.ok; c.onchange = () => { x.ok = c.checked; guardar(); };
    const s = document.createElement("span"); s.className = "titulo"; s.textContent = x.t; d.append(c, s); return d;
  }));
}
$("#nueva").addEventListener("submit", e => { e.preventDefault(); const t = $("#texto").value.trim(); if (!t) return; tareas.push({ t, ok: false }); $("#texto").value = ""; guardar(); });
$("#limpiar").onclick = () => { tareas = tareas.filter(x => !x.ok); guardar(); };
pintar();
