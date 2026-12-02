#!/usr/bin/env python3
"""Testes sintéticos do conversor, sem acesso ao microSD ou firmware."""
import hashlib
import tempfile
import unittest
from pathlib import Path
from PIL import Image
import preparar_assets as conv

class TestAssets(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root=Path(self.tmp.name)
        self.src=self.root/"src"
        self.src.mkdir()
        im=Image.new("RGB",(3,1))
        im.putdata([(255,0,0),(0,255,0),(0,0,255)])
        im.save(self.src/"base.png")
        a=Image.new("L",(3,1))
        a.putdata([0,127,255])
        a.save(self.src/"mask.png")
        self.spec={"schema_version":1,"firmware_target":"2.6","assets":[
          {"source":"base.png","path":"room/base.rgb565","format":"RGB565_LE","width":3,"height":1},
          {"source":"mask.png","path":"room/mask.a8","format":"A8","width":3,"height":1}]}
        self.out=self.root/"out"
    def test_rgb565_and_alpha(self):
        m=conv.prepare(self.spec,self.src,self.out)
        self.assertEqual((self.out/"room/base.rgb565").read_bytes(), bytes.fromhex("00f8e0071f00"))
        self.assertEqual((self.out/"room/mask.a8").read_bytes(),bytes([0,127,255]))
        for a in m["assets"]:
            self.assertEqual(hashlib.sha256((self.out/a["path"]).read_bytes()).hexdigest(),a["sha256"])
        self.assertEqual(m["total_size_bytes"],9)
    def test_no_overwrite(self):
        self.out.mkdir()
        sentinel=self.out/"keep.txt"
        sentinel.write_text("keep")
        with self.assertRaises(ValueError): conv.prepare(self.spec,self.src,self.out)
        self.assertEqual(sentinel.read_text(),"keep")
    def test_reject_traversal(self):
        self.spec["assets"][0]["path"]="../outside.rgb565"
        with self.assertRaises(ValueError): conv.prepare(self.spec,self.src,self.out)
        self.assertFalse(self.out.exists())
    def test_wrong_dimensions_no_partial_output(self):
        self.spec["assets"][1]["width"]=2
        with self.assertRaises(ValueError): conv.prepare(self.spec,self.src,self.out)
        self.assertFalse(self.out.exists())
    def test_incompatible_version(self):
        self.spec["firmware_target"]="2.5"
        with self.assertRaises(ValueError): conv.prepare(self.spec,self.src,self.out)
        self.assertFalse(self.out.exists())
if __name__=="__main__": unittest.main()
