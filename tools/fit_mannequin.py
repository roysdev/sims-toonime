"""Fit Meshy biped weights to the UE5 mannequin A-pose and bake the source walk.

Requires numpy and scipy. The reference supplies the joint profile only.
Keep both input GLBs outside the runtime package.
"""
import argparse
import json
import struct
from pathlib import Path

import numpy as np
from scipy.spatial.transform import Rotation, Slerp


class GLB:
    def __init__(self, path):
        raw = path.read_bytes()
        assert raw[:4] == b"glTF"
        end = 20 + struct.unpack_from("<I", raw, 12)[0]
        self.doc = json.loads(raw[20:end])
        self.data = raw[end+8:]
        self.skin = self.doc["skins"][0]
        self.joints = self.skin["joints"]
        self.nodes = [self.doc["nodes"][i] for i in self.joints]
        self.names = [n["name"] for n in self.nodes]
        self.parent = [-1] * len(self.nodes)
        for i, n in enumerate(self.nodes):
            for j in n.get("children", []):
                if j in self.joints:
                    child = self.joints.index(j)
                    assert child > i
                    self.parent[child] = i
        self.bind = np.linalg.inv(self.read(self.skin["inverseBindMatrices"]).reshape(-1,4,4).transpose(0,2,1))

    def read(self, index):
        a = self.doc["accessors"][index]
        view = self.doc["bufferViews"][a["bufferView"]]
        dtype = np.dtype({5126:"<f4", 5121:"u1", 5123:"<u2", 5125:"<u4"}[a["componentType"]])
        width = {"VEC3":3,"VEC2":2,"VEC4":4,"SCALAR":1,"MAT4":16}[a["type"]]
        offset = view.get("byteOffset",0) + a.get("byteOffset",0)
        return np.ndarray((a["count"],width), dtype, self.data, offset,
                          (view.get("byteStride",width*dtype.itemsize),dtype.itemsize)).astype(float)


def rotation_between(a, b):
    a, b = a/np.linalg.norm(a), b/np.linalg.norm(b)
    return Rotation.from_quat([*np.cross(a,b), 1+np.dot(a,b)]).as_matrix()


def local_matrices(world, parents):
    local = world.copy()
    for i, p in enumerate(parents):
        if p >= 0:
            local[...,i,:,:] = np.linalg.inv(world[...,p,:,:]) @ world[...,i,:,:]
    return local


def sample_walk(src):
    clip = src.doc["animations"][0]
    duration = max(src.read(s["input"])[-1,0] for s in clip["samplers"])
    times = np.linspace(0,duration,round(duration*30)+1)
    pose = np.repeat(local_matrices(src.bind,src.parent)[None],len(times),axis=0)
    for ch in clip["channels"]:
        target = ch["target"]
        if target["node"] not in src.joints:
            continue
        bone = src.joints.index(target["node"])
        s = clip["samplers"][ch["sampler"]]
        assert s["interpolation"] == "LINEAR"
        ts, a = src.read(s["input"])[:,0], src.read(s["output"])
        if target["path"] == "rotation":
            q = Rotation.from_quat(a)
            pose[:,bone,:3,:3] = (q[0] if len(ts)==1 else Slerp(ts,q)(times.clip(ts[0],ts[-1]))).as_matrix()
        elif target["path"] == "translation":
            pose[:,bone,:3,3] = np.stack([np.interp(times,ts,col) for col in a.T],axis=1)
    for i, p in enumerate(src.parent):
        if p >= 0:
            pose[:,i] = pose[:,p] @ pose[:,i]
    return times, pose


def fit(src, ref, height, quinn, dst, external=None):
    mesh = src.doc["meshes"][0]["primitives"][0]
    attr = mesh["attributes"]
    xyz = src.read(attr["POSITION"])
    scale = height / np.ptp(xyz[:,1])
    names = ref.names
    assert names[0] == "root" and "spine_05" in names and "neck_02" in names
    # Keep the reference bone axes. Place joints on the resident's own anatomy.
    bind = ref.bind.copy()
    bind[:,:3,3] *= height / 1.82
    target = src.bind.copy()
    target[:,:3,3] *= scale
    source = {name:i for i,name in enumerate(src.names)}
    mapping = dict(zip(src.names,src.names))
    mapping.update(spine_02="spine_03",spine_03="spine_05",head_end="head",headfront="head")
    for side in ("l","r"):
        mapping[f"middle_03_{side}_end"] = "middle_03_"+side
        mapping[f"ball_{side}_end"] = "ball_"+side
    indices = [names.index(mapping[n]) for n in src.names]
    main = {j:i for i,j in reversed(list(enumerate(indices)))}
    # Projected upper arm and forearm directions from both front and left sheets.
    # +X is the resident's left and +Z is forward.
    for side,sign in (("l",1),("r",-1)):
        def joint(name):
            return source[name+"_"+side]
        def align(start,end,direction):
            i,j = joint(start),joint(end)
            delta = src.bind[j,:3,3]-src.bind[i,:3,3]
            rot = rotation_between(delta,np.array(direction))
            target[i,:3,:3] = rot @ src.bind[i,:3,:3]
            target[j,:3,3] = target[i,:3,3] + scale*(rot @ delta)
        align("upperarm","lowerarm",(sign*(.70 if quinn else .71),-1,.035))
        align("lowerarm","hand",(sign*(.76 if quinn else .78),-1,.98 if quinn else 1.07))
        i = joint("hand")
        target[i,:3,:3] = rotation_between([sign,0,0],[sign*.47,-1,.68]) @ src.bind[i,:3,:3]
        # Meshy can estimate the hip sockets too close to the centerline.
        # Match knee spacing in the front view, preserving thigh length.
        hip = target[joint("thigh"),0,3]
        length = np.linalg.norm(src.bind[joint("calf"),:3,3]-src.bind[joint("thigh"),:3,3])*scale
        lateral = np.clip((sign*.067*height-hip)/length,-.35,.35)
        align("thigh","calf",(lateral,-np.sqrt(1-lateral**2),0))
        align("calf","foot",(sign*.042,-1,-.085))
        i,j = joint("foot"),joint("ball")
        target[j,:3,3] = target[i,:3,3]+scale*(src.bind[j,:3,3]-src.bind[i,:3,3])
    for j,i in main.items():
        bind[j,:3,3] = target[i,:3,3]
    for side,sign in (("l",1),("r",-1)):
        bind[names.index("thigh_"+side),0,3] = sign*.055*height
    for n in ("spine_02","spine_04","neck_02"):
        i = names.index(n)
        bind[i,:3,3] = (bind[i-1,:3,3]+bind[i+1,:3,3])*.5
    for i,p in enumerate(ref.parent):
        if i not in main and p>=0 and names[i] not in ("spine_02","spine_04","neck_02"):
            bind[i,:3,3] = bind[p,:3,3] + (ref.bind[i,:3,3]-ref.bind[p,:3,3])*height/1.82

    delta = target @ np.linalg.inv(src.bind)
    delta[:,:3,:3] *= scale
    for i in range(len(indices)):
        delta[i,:3,3] = target[i,:3,3]-delta[i,:3,:3]@src.bind[i,:3,3]
    joints = src.read(attr["JOINTS_0"]).astype(int)
    weights = src.read(attr["WEIGHTS_0"])
    # Close-set knees can receive weights from both legs. Keep each pant
    # leg independent, removing bridge triangles if Meshy fused the knees.
    legs = np.array([1 if n.endswith("_l") else -1 if n.endswith("_r") else 0 for n in src.names])
    side = np.where((legs[joints]*weights).sum(axis=1)>=0,1,-1)
    lower = xyz[:,1] < xyz[:,1].min()+.475*np.ptp(xyz[:,1])
    weights[lower[:,None] & (legs[joints]*side[:,None]<0)] = 0
    weights /= weights.sum(axis=1,keepdims=True)
    triangles = src.read(mesh["indices"]).astype(int).reshape(-1,3)
    bridges = lower[triangles].all(axis=1) & (np.ptp(side[triangles],axis=1)>0)
    triangles = triangles[~bridges].reshape(-1,1)
    skin = (delta[joints]*weights[:,:,None,None]).sum(axis=1)
    xyz = np.einsum("nij,nj->ni",skin[:,:3,:3],xyz)+skin[:,:3,3]
    normals = np.einsum("nij,nj->ni",skin[:,:3,:3],src.read(attr["NORMAL"]))
    normals /= np.linalg.norm(normals,axis=1,keepdims=True)
    floor = xyz[:,1].min()
    xyz[:,1] -= floor
    bind[1:,1,3] -= floor
    local = local_matrices(bind,ref.parent)
    nodes = []
    for i,n in enumerate(names):
        node = dict(name=n,translation=local[i,:3,3].tolist(),rotation=Rotation.from_matrix(local[i,:3,:3]).as_quat().tolist())
        nodes.append(node)
        if ref.parent[i]>=0:
            nodes[ref.parent[i]].setdefault("children",[]).append(i)

    raw = bytearray()
    views, accessors = [], []
    def append(data):
        raw.extend(bytes(-len(raw)%4))
        views.append(dict(buffer=0,byteOffset=len(raw),byteLength=len(data)))
        raw.extend(data)
        return len(views)-1

    def array(a,kind,fmt=5126,bounds=False):
        data = a.astype({5126:"<f4",5123:"<u2",5125:"<u4"}[fmt])
        spec = dict(bufferView=append(data.tobytes()),type=kind,count=len(data),componentType=fmt)
        if bounds:
            spec.update(min=data.min(axis=0).tolist(),max=data.max(axis=0).tolist())
        accessors.append(spec)
        return len(accessors)-1

    attributes = dict(POSITION=array(xyz,"VEC3",bounds=True),NORMAL=array(normals,"VEC3"),
        TEXCOORD_0=array(src.read(attr["TEXCOORD_0"]),"VEC2"),
        JOINTS_0=array(np.array(indices)[joints],"VEC4",5123),WEIGHTS_0=array(weights,"VEC4"))
    primitive = dict(attributes=attributes,indices=array(triangles,"SCALAR",5125),material=0,mode=4)
    skin = dict(name="UE5_Mannequin",skeleton=0,joints=list(range(len(names))),
                inverseBindMatrices=array(np.linalg.inv(bind).transpose(0,2,1),"MAT4"))
    image = src.doc["images"][0].copy()
    view = src.doc["bufferViews"][image["bufferView"]]
    offset = view.get("byteOffset",0)
    image["bufferView"] = append(src.data[offset:offset+view["byteLength"]])
    times, motion = sample_walk(src)

    tracks, samplers = [], []
    world = np.repeat(bind[None],len(times),axis=0)
    for i,p in enumerate(ref.parent):
        if p>=0:
            world[:,i] = world[:,p]@local[i]
        if i in main:
            j = main[i]
            world[:,i,:3,:3] = motion[:,j,:3,:3] @ target[j,:3,:3].T @ bind[i,:3,:3]
            if names[i]=="pelvis":
                world[:,i,:3,3] = bind[i,:3,3] + scale*(motion[:,j,:3,3]-src.bind[j,:3,3])
    walk = local_matrices(world,ref.parent)
    animated = set(main)
    if external:
        # A skinned, in-place UE5 export with the same local joint axes.
        # Resolve by name rather than requiring identical glTF node indices.
        if set(external.names) != set(names) or len(external.names) != len(names):
            raise ValueError("Walk needs the full UE5 reference profile")
        order = [external.names.index(n) for n in names]
        for i,j in enumerate(order):
            p = ref.parent[i]
            if external.parent[j] != (-1 if p<0 else order[p]):
                raise ValueError("Walk joint hierarchy differs at " + names[i])
        times, frames = sample_walk(external)
        frames = local_matrices(frames,external.parent)[:,order]
        walk = np.repeat(local[None],len(times),axis=0)
        walk[:,:,:3,:3] = frames[:,:,:3,:3]
        hip = names.index("pelvis")
        base = local_matrices(external.bind, external.parent)[order[hip],:3,3]
        ratio = np.linalg.norm(local[hip,:3,3])/np.linalg.norm(base)
        walk[:,hip,:3,3] += (frames[:,hip,:3,3]-base)*ratio
        animated = range(len(names))
    time = array(times[:,None],"SCALAR",bounds=True)
    for i in sorted(animated):
        rot = Rotation.from_matrix(walk[:,i,:3,:3]).as_quat()
        for k in range(1,len(rot)):
            if np.dot(rot[k],rot[k-1])<0:
                rot[k]*=-1
        for path,values,kind in [("rotation",rot,"VEC4"),("translation",walk[:,i,:3,3],"VEC3")]:
            if path=="translation" and names[i]!="pelvis":
                continue
            tracks.append(dict(sampler=len(samplers),target=dict(node=i,path=path)))
            samplers.append(dict(input=time,output=array(values,kind),interpolation="LINEAR"))
    nodes.append(dict(name=dst.stem,mesh=0,skin=0))
    raw.extend(bytes(-len(raw)%4))
    doc = dict(asset=dict(version="2.0",generator="Daybloom UE5 fitting tool"),
        nodes=nodes,scene=0,scenes=[dict(nodes=[0,len(names)])],skins=[skin],
        buffers=[dict(byteLength=len(raw))],bufferViews=views,accessors=accessors,
        images=[image],textures=[dict(source=0)],meshes=[dict(primitives=[primitive])],
        materials=[dict(pbrMetallicRoughness=dict(baseColorTexture=dict(index=0),metallicFactor=0))],
        animations=[dict(name="Walk",samplers=samplers,channels=tracks)])
    text = json.dumps(doc,separators=(",",":")).encode()
    text += b" "*(-len(text)%4)
    dst.write_bytes(struct.pack("<4sIII4s",b"glTF",2,28+len(text)+len(raw),len(text),b"JSON")+
                    text+struct.pack("<I4s",len(raw),b"BIN\0")+raw)
    print(dst,len(names),"bones",len(xyz),"vertices",round(np.ptp(xyz[:,1]),3),"m")


if __name__=="__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("mesh",type=Path)
    parser.add_argument("reference",type=Path)
    parser.add_argument("output",type=Path)
    parser.add_argument("--quinn",action="store_true")
    parser.add_argument("--walk",type=Path,help="Override the Meshy walk with an in-place UE5 mannequin GLB")
    args = parser.parse_args()
    fit(GLB(args.mesh),GLB(args.reference),1.69 if args.quinn else 1.81,args.quinn,args.output,GLB(args.walk) if args.walk else None)
