import { suma } from "./modulo.js";
onmessage = e => postMessage(suma(e.data, 4));
