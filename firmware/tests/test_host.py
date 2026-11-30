"""Gera o modelo de teste a partir do Model.h que será usado no firmware e compila o header real."""
import argparse, pathlib, shutil, subprocess, tempfile
parser=argparse.ArgumentParser()
parser.add_argument('painel',type=pathlib.Path,help='Pasta firmware/Painel já com o patch aplicado')
args=parser.parse_args()
src=args.painel.resolve()
gxx=shutil.which('g++') or shutil.which('clang++')
if not gxx: raise SystemExit('É preciso ter g++ ou clang++ para executar o teste host.')
with tempfile.TemporaryDirectory() as tmp:
    p=pathlib.Path(tmp)
    model=(src/'Model.h').read_text(encoding='utf-8')
    model='\n'.join(l for l in model.splitlines() if not l.startswith('#include <Arduino.h>') and not l.startswith('#include "board_hal.h"'))
    (p/'ModelForHost.h').write_text(model,encoding='utf-8')
    out=p/('test.exe' if __import__('os').name=='nt' else 'test')
    subprocess.run([gxx,'-std=c++17','-Wall','-Wextra','-Wno-unused-function','-I',str(p),'-I',str(src),str(pathlib.Path(__file__).with_name('test_panel_home_v2.cpp')), '-o',str(out)],check=True)
    subprocess.run([str(out)],check=True)
