"""Crop and align licensed wreck scans, keeping the scan UVs and original colour."""
import io
import json
import struct
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT/"Saved"/"Wrecks"


def read(path):
    data = path.read_bytes()
    size, = struct.unpack_from("<I", data, 12)
    gl = json.loads(data[20:20+size])
    buf = memoryview(data)[28+size:]

    def view(i):
        v = gl["bufferViews"][i]
        off = v.get("byteOffset", 0)
        return buf[off:off+v["byteLength"]]

    def attr(i):
        a = gl["accessors"][i]
        n = {"VEC3":3,"VEC2":2,"SCALAR":1}[a["type"]]
        dt = {5126:"<f4",5125:"<u4",5123:"<u2"}[a["componentType"]]
        return np.frombuffer(view(a["bufferView"]), dt, a["count"]*n, a.get("byteOffset",0)).reshape(-1,n)

    pos, tex, normal, faces = [], [], [], []
    cols = 1 if len(gl["materials"]) == 1 else 2
    rows = (len(gl["materials"])+cols-1)//cols
    def walk(i, matrix):
        node = gl["nodes"][i]
        assert not set(node).intersection(("translation","rotation","scale"))
        if "matrix" in node:
            matrix = matrix @ np.array(node["matrix"]).reshape(4,4).T
        for child in node.get("children",[]):
            walk(child,matrix)
        if "mesh" in node:
            for p in gl["meshes"][node["mesh"]]["primitives"]:
                mat = p.get("material",0)
                a = p["attributes"]
                faces.append(attr(p["indices"]).astype(np.int32).reshape(-1,3)+sum(map(len,pos)))
                pos.append(attr(a["POSITION"]) @ matrix[:3,:3].T + matrix[:3,3])
                normal.append(attr(a["NORMAL"]) @ matrix[:3,:3].T)
                uv = np.clip(attr(a["TEXCOORD_0"]),0,1)
                tex.append((uv+[mat%cols,mat//cols])/[cols,rows])
    for i in gl["scenes"][0]["nodes"]:
        walk(i,np.eye(4))
    for i,material in enumerate(gl["materials"]):
        ix = gl["textures"][material["pbrMetallicRoughness"]["baseColorTexture"]["index"]]["source"]
        patch = Image.open(io.BytesIO(view(gl["images"][ix]["bufferView"]))).convert("RGB")
        if not i:
            w,h = patch.size
            img = Image.new("RGB",(cols*w,rows*h))
        img.paste(patch, (i%cols*w,i//cols*h))
    return tuple(np.concatenate(a) for a in (pos,tex,normal,faces)) + (img,)
