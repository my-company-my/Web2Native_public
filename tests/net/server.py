#!/usr/bin/env python3
"""Servidor local para probar fetch, WebSocket, EventSource y XMLHttpRequest. Uso: server.py [puerto] (requiere aiohttp)."""
import asyncio, json, os, sys
from aiohttp import web, WSMsgType
HERE = os.path.dirname(os.path.abspath(__file__))
async def echo(r):
    b = await r.read(); h = {k.lower(): v for k, v in r.headers.items() if k.lower().startswith('x-') or k.lower() in ('content-type', 'authorization')}
    if h.get('content-type', '').startswith('multipart'): h['content-type'] = 'multipart'; b = b''.join(l + b'\n' for l in b.split(b'\r\n') if not l.startswith(b'--'))
    return web.json_response({'method': r.method, 'headers': dict(sorted(h.items())), 'len': len(b), 'body': b.decode('latin1')[:300]})
async def redir(r): return web.Response(status=int(r.query.get('s', 302)), headers={'location': r.query.get('to', '/echo')})
async def loop_(r): return web.Response(status=302, headers={'location': '/loop'})
async def status(r): return web.Response(status=int(r.query['s']), text='cuerpo', headers={'x-a': '1'})
async def slow(r):
    s = web.StreamResponse(headers={'content-type': 'text/plain'}); await s.prepare(r)
    for i in range(5): await s.write(b'parte%d;' % i); await asyncio.sleep(.05)
    return s
async def hang(r): await asyncio.sleep(20); return web.Response(text='tarde')
async def big(r): return web.Response(body=bytes(i * 7 % 251 for i in range(300000)), headers={'content-type': 'application/octet-stream'})
async def gz(r): x = web.Response(text='hola ' * 1000); x.enable_compression(web.ContentCoding.gzip); return x
async def setc(r): x = web.Response(text='ok'); x.set_cookie('k', 'v1'); return x
async def getc(r): return web.Response(text=json.dumps(dict(r.cookies)))
async def sse(r):
    s = web.StreamResponse(headers={'content-type': 'text/event-stream'}); await s.prepare(r); last = r.headers.get('last-event-id', '')
    if last: await s.write(b'data: reconecta ' + last.encode() + b'\n\n'); await asyncio.sleep(1); return s
    await s.write('retry: 60\n: comentario\ndata: uno\ndata: dos\nid: 7\n\nevent: otro\ndata: {"a":'.encode()); await asyncio.sleep(.05); await s.write('"ñ"}\r\n\r\n'.encode()); return s
async def ws(r):
    w = web.WebSocketResponse(protocols=('chat', 'bin')); await w.prepare(r)
    async for m in w:
        if m.type == WSMsgType.TEXT:
            if m.data == 'cierra': await w.close(code=4001, message='adiós'.encode()); break
            await w.send_str('eco ' + m.data)
        elif m.type == WSMsgType.BINARY: await w.send_bytes(m.data[::-1])
    return w
app = web.Application(client_max_size=1 << 28)
for p, h in dict(echo=echo, redir=redir, loop=loop_, status=status, slow=slow, hang=hang, big=big, gz=gz, setc=setc, getc=getc, sse=sse, ws=ws).items(): app.router.add_route('*', '/' + p, h)
app.router.add_get('/', lambda r: web.FileResponse(HERE + '/index.html')); app.router.add_static('/', HERE)
if __name__ == '__main__': web.run_app(app, host='127.0.0.1', port=int(sys.argv[1]) if len(sys.argv) > 1 else 8765, print=None)
