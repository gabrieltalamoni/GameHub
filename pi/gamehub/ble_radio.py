"""Turnos FIFO por adaptador, compartilhados pelos loops asyncio do GameHub."""
import asyncio
from collections import deque
from contextlib import asynccontextmanager
import threading

_guard = threading.Lock()
_queues = {}


@asynccontextmanager
async def turn(adapter):
    ticket = object()
    with _guard:
        queue = _queues.setdefault(adapter, deque())
        queue.append(ticket)
    try:
        while True:
            with _guard:
                if queue[0] is ticket:
                    break
            await asyncio.sleep(.1)
        yield
    finally:
        with _guard:
            queue.remove(ticket)
            if not queue:
                del _queues[adapter]
