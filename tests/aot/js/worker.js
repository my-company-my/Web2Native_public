function desborde() { let n = 0; const f = () => { n++; f(); }; try { f(); } catch (e) { return [e.name, n > 100]; } }
function fib(n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
onmessage = e => postMessage({ fib: fib(e.data.n), window: typeof window, desborde: desborde() });
