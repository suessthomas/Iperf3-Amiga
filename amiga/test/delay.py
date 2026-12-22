# TCP proxy that delays everything by 0.4 s in both directions: delay.py listenport targetport
import asyncio,sys
D=0.4; L,T=map(int,sys.argv[1:])
async def pump(r,w):
    q=asyncio.Queue(64); loop=asyncio.get_running_loop()
    async def out():
        while (x:=await q.get()) is not None:
            await asyncio.sleep(max(0,x[0]-loop.time())); w.write(x[1]); await w.drain()
        w.close()
    t=asyncio.create_task(out())
    try:
        while b:=await r.read(65536): await q.put((loop.time()+D,b))
    except OSError: pass
    await q.put(None)
    try: await t
    except OSError: pass
async def conn(r,w):
    r2,w2=await asyncio.open_connection('127.0.0.1',T); await asyncio.gather(pump(r,w2),pump(r2,w))
async def main():
    async with await asyncio.start_server(conn,'127.0.0.1',L) as s: await s.serve_forever()
asyncio.run(main())
