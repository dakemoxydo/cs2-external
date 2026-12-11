"""Synthetic packer cases plus independent production C++ loader comparison."""
import copy
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"scripts"))
import pack_map_geometry as packer

NATIVE = sys.argv.pop(1) if len(sys.argv)>1 else None


def fixture():
    binary=b"".join(struct.pack("<fffI",*position,0xDEADBEEF) for position in ((0,0,0),(10,0,0),(0,10,0)))
    binary+=struct.pack("<HHH",0,1,2)+b"\0\0"+b"unused normal data"+b"\0\0"
    binary+=b"\0"*(-len(binary)%4)
    doc={"asset":{"version":"2.0"},"buffers":[{"byteLength":len(binary)}],
         "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":48,"byteStride":16},
                        {"buffer":0,"byteOffset":48,"byteLength":6}],
         "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},
                      {"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}],
         "meshes":[{"name":name,"primitives":[{"attributes":{"POSITION":0,"NORMAL":0},"indices":1,"material":0}]}
                   for name in ("physics_group","physics_playerclip","physics_grenadeclip")],
         "materials":[{"name":"discarded material"}],"nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}],"scene":0}
    return doc,binary


def encode(doc,binary):
    text=json.dumps(doc,separators=(",",":")).encode();text+=b" "*(-len(text)%4)
    return struct.pack("<4sIII4s",b"glTF",2,28+len(text)+len(binary),len(text),b"JSON")+text+struct.pack("<I4s",len(binary),b"BIN\0")+binary


class Packing(unittest.TestCase):
    def test_strided_elements_names_and_scene(self):
        doc,binary=fixture();packed,_=packer.pack(encode(doc,binary));result=packer.Glb(packed)
        self.assertEqual([m['name'] for m in result.doc['meshes']],[m['name'] for m in doc['meshes']])
        self.assertEqual(result.doc['nodes'],doc['nodes'])
        self.assertNotIn('materials',result.doc)
        self.assertEqual(result.doc['meshes'][0]['primitives'][0]['attributes'],{'POSITION':0})
        self.assertEqual(result.accessor(0,True)[1],struct.pack('<9f',0,0,0,10,0,0,0,10,0))
        self.assertEqual(result.accessor(1,False)[1],struct.pack('<3H',0,1,2))
        self.assertLess(len(packed),len(encode(doc,binary)))
        self.assertEqual(packer.pack(packed)[0],packed)

    def test_production_loader_and_saved_output(self):
        self.assertIsNotNone(NATIVE,'Production comparison executable required')
        with tempfile.TemporaryDirectory() as temporary:
            root=Path(temporary);original=root/'original';packed=root/'packed';original.mkdir()
            doc,binary=fixture();source=original/'fixture.glb';source.write_bytes(encode(doc,binary))
            report=packer.pack_file(source,packed/source.name)
            self.assertEqual(report['geometry_check'],'passed')
            subprocess.run([NATIVE,str(original),str(packed)],check=True)
            self.assertEqual(list(packed.glob('*.tmp')),[])

    def test_truncated_and_bad_headers(self):
        doc,binary=fixture();data=encode(doc,binary)
        for value in (b'',data[:24],data[:-1],b'BAD!'+data[4:]):
            with self.subTest(length=len(value)),self.assertRaises((ValueError,struct.error)):
                packer.pack(value)

    def test_invalid_layouts(self):
        original,binary=fixture()
        for kind in range(7):
            doc=copy.deepcopy(original)
            if kind==0: doc['accessors'][0]['count']=True
            if kind==1: doc['bufferViews'][0]['byteStride']=8
            if kind==2: doc['accessors'][0]['sparse']={}
            if kind==3: doc['buffers'][0]['uri']='external.bin'
            if kind==4: doc['bufferViews'][0]['byteLength']=9999
            if kind==5: doc['accessors'][1]['componentType']=5126
            if kind==6: doc['extensionsRequired']=['unknown']
            with self.subTest(kind=kind),self.assertRaises(ValueError):
                packer.pack(encode(doc,binary))

    def test_invalid_triangle_index(self):
        doc,binary=fixture();binary=binary[:48]+struct.pack('<3H',0,1,3)+binary[54:]
        with self.assertRaises(ValueError): packer.pack(encode(doc,binary))

    def test_failure_does_not_replace_destination(self):
        with tempfile.TemporaryDirectory() as temporary:
            root=Path(temporary);source=root/'bad.glb';destination=root/'kept.glb'
            source.write_bytes(b'bad input');destination.write_bytes(b'previous artifact')
            with self.assertRaises(ValueError): packer.pack_file(source,destination)
            self.assertEqual(destination.read_bytes(),b'previous artifact')


if __name__=='__main__': unittest.main()
