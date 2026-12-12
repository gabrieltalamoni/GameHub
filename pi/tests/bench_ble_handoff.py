"""Compara o repasse da fila de referência com a branch atual, sem hardware."""
import asyncio
import importlib.util
from pathlib import Path
import statistics
import sys
import time

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"gamehub"))
import ble_radio


async def run(turn):
    samples=[]
    for _ in range(12):
        async def waiter():
            async with turn("simulado"):
                return time.perf_counter()
        async with turn("simulado"):
            task=asyncio.create_task(waiter())
            await asyncio.sleep(.005)
            released=time.perf_counter()
        samples.append(1000*((await task)-released))
    return round(statistics.median(samples),3),round(max(samples),3)


if __name__=="__main__":
    spec=importlib.util.spec_from_file_location("baseline",sys.argv[1])
    baseline=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(baseline)
    for label,turn in [("base",baseline.turn),("v2",ble_radio.turn)]:
        print(label,"mediana/max ms",asyncio.run(run(turn)))
