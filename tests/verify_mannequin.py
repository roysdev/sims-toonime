"""Optional offline checks for the two packaged UE5 GLBs. Run with the fitting dependencies."""

import sys
from pathlib import Path

import numpy as np
from scipy.spatial.transform import Rotation

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "tools"))
from fit_mannequin import GLB, local_matrices, sample_walk


def check(resident, quinn):
    model = GLB(root / "large_assets" / "models" / f"{resident}-meshy.glb")
    assert len(set(model.names)) == len(model.names) == 161
    assert model.names[0] == "root" and model.names[1] == "pelvis"
    local = local_matrices(model.bind, model.parent)
    for i, node in enumerate(model.nodes):
        np.testing.assert_allclose(node["translation"], local[i, :3, 3], atol=1e-5)
        rot = Rotation.from_quat(node["rotation"]).as_matrix()
        np.testing.assert_allclose(rot, local[i, :3, :3], atol=1e-5)
    for sign, side in ((1, "_l"), (-1, "_r")):
        def point(joint):
            return model.bind[model.names.index(joint + side), :3, 3]

        upper = point("lowerarm") - point("upperarm")
        lower = point("hand") - point("lowerarm")
        # Both projections matter. A flat A-pose passes a front-only check.
        np.testing.assert_allclose(upper / -upper[1], [sign * (.70 if quinn else .71), -1, .035], atol=.01)
        np.testing.assert_allclose(lower / -lower[1], [sign * (.76 if quinn else .78), -1, .98 if quinn else 1.07], atol=.01)
        assert sign * point("foot")[0] > sign * point("calf")[0] > sign * point("thigh")[0]

    primitive = model.doc["meshes"][0]["primitives"][0]
    attributes = primitive["attributes"]
    xyz = model.read(attributes["POSITION"])
    assert abs(xyz[:, 1].min()) < 1e-5
    joints = model.read(attributes["JOINTS_0"]).astype(int)
    weights = model.read(attributes["WEIGHTS_0"])
    np.testing.assert_allclose(weights.sum(axis=1), 1, atol=1e-5)
    times, frames = sample_walk(model)
    assert len(times) > 2 and times[-1] > 0 and np.isfinite(frames).all()
    for frame in frames:
        delta = frame @ np.linalg.inv(model.bind)
        skin = (delta[joints] * weights[:, :, None, None]).sum(axis=1)
        posed = np.einsum("nij,nj->ni", skin[:, :3, :3], xyz) + skin[:, :3, 3]
        assert np.isfinite(posed).all() and np.ptp(posed[:, 1]) < 2.1
    print(resident, len(model.names), "bones,", len(times), "walk samples")
    return model.names, model.parent


if __name__ == "__main__":
    flor = check("flor", True)
    elio = check("elio", False)
    assert flor == elio, "Resident hierarchies differ"
