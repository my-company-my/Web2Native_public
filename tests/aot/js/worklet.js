export class Medio extends AudioWorkletProcessor {
  static get parameterDescriptors() { return [{ name: "g", defaultValue: .5 }]; }
  process(entradas, salidas, p) { for (const canal of salidas[0]) canal.fill(p.g[0]); return true; }
}
registerProcessor("medio", Medio);
