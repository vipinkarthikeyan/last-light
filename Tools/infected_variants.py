"""Bake body and cranial variations of the project's CC0 zombie, keeping its rig and skin weights.
Run in normal Python with NumPy, then via Unreal's Python commandlet.
"""
from pathlib import Path
import struct
import zlib

root=Path(__file__).resolve().parents[1]
src=root/'SourceAssets/Zombies/ScaryZombie'
out=root/'Saved'/'InfectedVariants'
kinds=['Heavy','Hollow','Caller']

def bake(kind):
    import numpy as np
    fb=bytearray((src/'zombi_OBJ_Textures.fbx').read_bytes())
    assert struct.unpack_from('<I',fb,23)[0]==7700
    header=fb.index(b'Verticesd')+9
    count,enc,n=struct.unpack_from('<III',fb,header)
    assert enc==1 and count==427641
    start=header+12
    v=np.frombuffer(zlib.decompress(fb[start:start+n]),dtype='<f8').reshape(-1,3)*180
    x,y,z=v.T.copy()
    def rise(a,b,t):
        r=np.clip((t-a)/(b-a),0,1)
        return r*r*(3-2*r)
    def bell(a,w,t): return np.exp(-((t-a)/w)**2)
    torso=rise(67,101,y)*(1-rise(136,155,y))*(1-rise(20,43,abs(x)))
    face=rise(148,153,y)*(1-rise(172,177,y))
    cheek=face*bell(159,3,y)
    arms=rise(24,46,abs(x))*(1-rise(68,81,abs(x)))*rise(110,127,y)
    if kind=='Heavy':
        v[:,0]+=x*(.32*torso+.19*cheek+.11*bell(173,4,y))
        v[:,2]+=z*(.43*torso+.31*arms+.24*bell(95,20,y))
        v[:,1]+=(y-133)*arms*.31 + 3*bell(137,7,y)*torso
        v[:,2]+=1.5*bell(168,1.7,y)*rise(8,15,z)
    elif kind=='Hollow':
        v[:,0]-=x*(.22*torso+.11*cheek+.15*bell(173,4,y))
        v[:,2]-=z*(.23*torso+.25*arms+.09*cheek)
        v[:,1]-=1.4*bell(153,4,y)*rise(7,13,z)
        v[:,0]+=.9*cheek
    else:
        throat=bell(143,7,y)*bell(0,6,x)
        v[:,2]+=throat*(3+1.4*np.sin(y*1.9))*rise(0,7,z)
        v[:,0]+=x*(.17*bell(151,4,y)+.16*throat-.10*torso)
        v[:,1]-=2.45*bell(151,2.4,y)*rise(7,13,z)
        v[:,0]-=1.05*bell(152,3,y)
    packed=zlib.compress(np.round(v/180,6).astype('<f8').tobytes(),9)
    # FBX 7.7 uses absolute end offsets in each record, including sibling branches.
    delta=len(packed)-n
    def fix(offset):
        end,num,props,name=struct.unpack_from('<QQQB',fb,offset)
        if end==0: return 0
        assert offset<end<=len(fb)
        if end>=start+n:
            struct.pack_into('<Q',fb,offset,end+delta)
        if offset+25+name==header-1:
            struct.pack_into('<Q',fb,offset+16,props+delta)
        child=offset+25+name+props
        while child and child<end: child=fix(child)
        return end
    node=27
    while node: node=fix(node)
    struct.pack_into('<I',fb,header+8,len(packed))
    fb[start:start+n]=packed
    out.mkdir(exist_ok=True)
    (out/(kind+'.fbx')).write_bytes(fb)

try:
    import unreal as u
except ImportError:
    for k in kinds: bake(k)
else:
    dest='/Game/Characters/Zombie'
    base=u.load_asset(dest+'/SK_Zombie')
    u.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    for kind in kinds:
        ui=u.FbxImportUI()
        for key,value in dict(automated_import_should_detect_type=False,
            mesh_type_to_import=u.FBXImportType.FBXIT_SKELETAL_MESH,import_as_skeletal=True,
            skeleton=base.get_editor_property('skeleton'),import_mesh=True,import_animations=False,
            import_materials=False,import_textures=False,create_physics_asset=False).items():
            ui.set_editor_property(key,value)
        t=u.AssetImportTask()
        t.filename=str(out/(kind+'.fbx'))
        t.destination_path=dest
        t.destination_name='SK_'+kind
        t.automated=t.replace_existing=t.save=True
        t.options=ui
        t.factory=u.FbxFactory()
        u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
        mesh=next(x for x in (u.load_asset(p) for p in t.imported_object_paths) if isinstance(x,u.SkeletalMesh))
        mesh.set_editor_property('physics_asset',base.get_editor_property('physics_asset'))
        u.EditorAssetLibrary.save_loaded_asset(mesh,False)
        u.log('Baked variant '+mesh.get_path_name())

