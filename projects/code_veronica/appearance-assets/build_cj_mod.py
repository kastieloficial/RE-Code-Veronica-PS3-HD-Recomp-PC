"""Builds the CJ bonus appearance (assets/cj/cj_mod.bin) from the fan-made
"GTA SA - Carl Johnson" FBX (Sketchfab, CC Attribution).

The output holds only data made from that FBX: the fitted mesh, its skin weights
and its DXT1 textures. The 22 skeleton records are left zeroed; the port fills
them, and adds the male motions, from the player's own pl01.arc at runtime
(cv_appearance_prepare.cpp). pl01.arc and pl00w00.arc are read here only to fit
the mesh to the player rig and to the native wrist; nothing of theirs is written.

  python build_cj_mod.py <fbx-folder> <system-folder> <output.bin> [--arc test.arc]
"""
import io
from itertools import permutations
import math
from pathlib import Path
import re
import struct
import sys
import zlib
from collections import defaultdict

from PIL import Image

HERE = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE))
from prepare_humanoids import H, U, P, archive, parts, player, resources, rig


def field(text, name, scalar=float):
    number = r"[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?"
    values = re.search(r"^\s*" + name + r":\s*(" + number + r"(?:\s*,\s*" + number + r")*)", text, re.M)[1]
    return [scalar(value) for value in values.strip().split(",")]


def joint(name):
    if name.startswith("head"):
        return 4 if name.endswith("neck lower") else 5
    if name.startswith("spine"):
        return 3 if name.endswith(("middle", "upper")) else 2
    if name.startswith("arm "):
        side = 0 if " left " in name else 4
        if name.endswith("shoulder 1"):
            return 6 + side
        if name.endswith("shoulder 2"):
            return 7 + side
        if name.endswith("elbow"):
            return 8 + side
        return 9 + side
    if name.startswith("leg "):
        side = 0 if " left " in name else 4
        return 14 + side + ("thigh", "knee", "ankle", "toes").index(name.split()[-1])
    return 1


def texture_record(template, image, prefix):
    result = bytearray(prefix)
    for level in range(8):
        size = max(1, 256 >> level)
        mip = image.resize((size, size), Image.Resampling.LANCZOS)
        output = io.BytesIO()
        mip.save(output, format="DDS", pixel_format="DXT1")
        dds = output.getvalue()
        expected = max(1, (size + 3) // 4) ** 2 * 8
        assert dds[84:88] == b"DXT1" and len(dds[128:]) == expected
        result.extend(dds[128:])
    assert len(result) == len(template)
    return result


def make_strips(triangles):
    # Join only equal corner attributes with the correct alternating winding.
    edges = defaultdict(list)
    for i, triangle in enumerate(triangles):
        for k in range(3):
            a, b, c = triangle[k:] + triangle[:k]
            edges[a, b].append((i, c))
    remaining = set(range(len(triangles)))
    for index, triangle in enumerate(triangles):
        if index not in remaining:
            continue
        best_strip, best_ids = [], set()
        for k in range(3):
            strip, used = list(triangle[k:] + triangle[:k]), {index}
            while True:
                a, b = strip[-2:]
                edge = (b, a) if len(strip) & 1 else (a, b)
                next_triangle = next(((i, c) for i, c in edges[edge] if i in remaining and i not in used), None)
                if next_triangle is None:
                    break
                i, c = next_triangle
                strip.append(c)
                used.add(i)
            if len(strip) > len(best_strip):
                best_strip, best_ids = strip, used
        remaining.difference_update(best_ids)
        yield best_strip


def fit_axis(value, anchors):
    pairs = list(zip(anchors, anchors[1:]))
    for (source, target), (end, target_end) in pairs:
        if value <= end or end == anchors[-1][0]:
            return target + (value - source) * (target_end - target) / (end - source)


def skin_weight(influences, target):
    """The game blends a joint toward its parent with a coefficient of 0–9."""
    dominant = max(influences, key=influences.get)
    total = sum(influences.values())
    for bone, weight in sorted(influences.items(), key=lambda item: item[1], reverse=True):
        parent = target[bone]["parent"]
        if weight > 0.015 and parent in influences and dominant in (bone, parent):
            return bone, min(9, round(9 * weight / total))
    return dominant, 9


def transition(value, lower, upper):
    t = max(0.0, min(1.0, (value - lower) / (upper - lower)))
    return t * t * (3.0 - 2.0 * t)


def shape_body(x, depth, height, shoulder, elbow):
    lateral = abs(x)
    body_mask = 1.0 - transition(lateral, 5.25, 8.75)
    torso = transition(height, 28.0, 36.0) * (1.0 - transition(height, 55.0, 63.0)) * body_mask
    hips = transition(height, 28.0, 34.0) * (1.0 - transition(height, 41.0, 46.0)) * body_mask
    back = transition(depth, -1.25, 1.25)
    torso_scale = 1.0 + 0.13 * torso - 0.18 * hips * back
    depth = -1.25 + (depth + 1.25) * torso_scale

    # Add volume across the upper arm, fading out before the cuff.
    arm = transition(lateral, 7.0, 10.5) * (1.0 - transition(lateral, 17.0, 23.0))
    arm *= transition(height, 48.0, 53.0)
    arm_scale = 1.0 + 0.16 * arm
    t = max(0.0, min(1.0, (lateral - abs(shoulder[0])) / (abs(elbow[0]) - abs(shoulder[0]))))
    center_y = -(shoulder[2] + t * (elbow[2] - shoulder[2]))
    center_z = shoulder[1] + t * (elbow[1] - shoulder[1])
    # In the arm's horizontal bind pose, this offset turns outward when
    # the arm lowers. It fades before the wrist so the native hand still fits.
    arm_mask = transition(height, 48.0, 53.0)
    upper_clearance = 1.7 * transition(lateral, 8.0, 14.0)
    forearm_mix = transition(lateral, 18.0, 24.0)
    # Guide the lower arm in a separate, shallow curve. The lower arm used
    # to turn back in too early before reaching the fixed wrist contour.
    forearm_clearance = 1.35 * (1.0 - transition(lateral, 24.0, 28.3))
    clearance = arm_mask * ((1.0 - forearm_mix) * upper_clearance + forearm_mix * forearm_clearance)
    return (center_y + (depth - center_y) * arm_scale,
            center_z + (height - center_z) * arm_scale + clearance,
            torso_scale * arm_scale, arm_scale)


# Slimmer silhouette (user request): the torso narrows toward the spine and
# each leg toward its own bone line. The shoulders, arms, hands, head and every
# joint keep their positions, so the motions and the native hands still fit.
TORSO_NARROW = 0.19
LEG_NARROW = 0.20
LEG_CLOSE = 0.08


def narrow(point, target):
    x, y, z = point
    hip = target[1]["world"]
    rel = lambda i: [target[i]["world"][a] - hip[a] for a in range(3)]
    lateral = abs(x)
    side = 1 if x >= 0 else -1
    shoulder = abs(rel(7)[0])
    shoulder_y = rel(7)[1]
    # Torso: full effect below the armpits, fading out across the shoulders
    # (the bind-pose arms are horizontal there) and past the shoulder joint.
    torso = TORSO_NARROW * (1 - transition(y, shoulder_y - 1.2, shoulder_y - 0.2)) * (1 - transition(lateral, shoulder, 1.1 * shoulder))
    torso_x = x * (1 - torso)
    # Legs: shrink around the thigh-knee-ankle line at this height.
    thigh, knee, ankle = rel(14), rel(15), rel(16)
    if y >= knee[1]:
        t = (y - knee[1]) / (thigh[1] - knee[1])
        line = knee[0] + t * (thigh[0] - knee[0])
    else:
        t = max(0.0, min(1.0, (y - ankle[1]) / (knee[1] - ankle[1])))
        line = ankle[0] + t * (knee[0] - ankle[0])
    centre = side * abs(line) * transition(lateral, 0.05, 0.5)
    leg_x = centre + (x - centre) * (1 - LEG_NARROW)
    # Slightly closer stance: shift each leg toward the midline, from nothing
    # at the hip to LEG_CLOSE at the knee and below (the inner gap stays open).
    leg_x -= side * LEG_CLOSE * transition(-y, -(thigh[1] - 0.5), -knee[1]) * transition(lateral, 0.05, 0.5)
    blend = transition(y, thigh[1] - 1.5, thigh[1] + 0.5)
    new_x = blend * torso_x + (1 - blend) * leg_x
    scale = blend * (1 - torso) + (1 - blend) * (1 - LEG_NARROW)
    return (new_x, y, z), scale


def fit_skin(influences, target, x, height):
    bone, amount = skin_weight(influences, target)
    lateral = abs(x)
    if bone in (1, 2, 14, 18) and 33.5 <= height <= 42.5:
        # Guide the waistband toward the pelvis and pass into the thigh
        # gradually. Keep the center of the crotch from following one leg.
        thigh = 14 if x >= 0 else 18
        amount = round(9 * (1 - transition(height, 33.5, 42.5)) * transition(lateral, 0.3, 2.8))
        return (thigh, amount) if amount else (1, 9)
    if bone in (6, 7, 8, 10, 11, 12):
        side = 0 if x >= 0 else 4
        if 4.0 <= lateral <= 11.5 and bone in (6, 7, 10, 11):
            return 7 + side, round(9 * transition(lateral, 4.0, 11.5))
        if 15.0 <= lateral <= 21.5:
            return 8 + side, round(9 * transition(lateral, 15.0, 21.5))
    return bone, amount


def fit_equipment_cuffs(vertices, skin, faces, target, hands):
    count = len(skin) // 4
    points = [struct.unpack_from(">3f", vertices, 32 * i) for i in range(count)]
    removed, retained = set(), set()
    for triangles in faces:
        for face in triangles:
            indices = [corner[0] for corner in face]
            joints = [skin[4 * i] for i in indices]
            destination = removed if all(j in (9, 13) for j in joints) else retained
            destination.update(points[i] for i, joint in zip(indices, joints) if joint in (9, 13))
    hip = target[1]["world"]
    for name, kind, *_, record in hands:
        if kind != 0x0a736313:
            continue
        side = 1 if name.split(b"\0", 1)[0].endswith(b"_R") else -1
        wrist = [target[9 if side > 0 else 13]["world"][a] - hip[a] for a in range(3)]
        seam = sorted(p for p in removed & retained if p[0] * side > 0)
        hand = record[4:4 + U(record, 0)]
        geo = 16 + U(hand, 16 + U(hand, 12) + 4)
        buf = 16 + U(hand, geo)
        samples = [struct.unpack_from(">3f", hand, buf + 64 + 32 * i) for i in range(H(hand, buf + 6))]
        cuff = [tuple(p[a] + wrist[a] for a in range(3)) for p in samples if abs(p[0]) < 0.04]
        assert len(cuff) == len(seam) == 6, f"Unexpected wrist contour: {len(seam)} / {len(cuff)}"

        def center(loop):
            return [sum(p[a] for p in loop) / len(loop) for a in range(3)]

        old, new = center(seam), center(cuff)
        span = lambda loop, a: max(p[a] for p in loop) - min(p[a] for p in loop)
        ratio = [1.0, *[span(cuff, a) / span(seam, a) for a in (1, 2)]]

        def shaped(p):
            return tuple(new[a] + ratio[a] * (p[a] - old[a]) for a in range(3))

        # The winding is already encoded in the faces. Find the closest
        # cuff vertex for each ring corner without changing that topology.
        best = min(permutations(cuff), key=lambda ring: sum(math.dist(shaped(p), q) ** 2 for p, q in zip(seam, ring)))
        matched = dict(zip(seam, best))
        seam_pairs = set(seam)
        for i, point in enumerate(points):
            if point[0] * side <= 0 or skin[4 * i] not in ((8, 9) if side > 0 else (12, 13)):
                continue
            if point in seam_pairs:
                at = 4 * i
                wrist_index = 9 if side > 0 else 13
                skin[at:at + 4] = bytes((wrist_index, 9, wrist_index, 9))
                result = matched[point]
            else:
                t = transition(point[0] * side, abs(wrist[0]) - 2.35, abs(wrist[0]) - 0.08)
                result = tuple(p + t * (q - p) for p, q in zip(point, shaped(point)))
            struct.pack_into(">3f", vertices, 32 * i, *result)
        print(f"Wrist {side:+}: ring center offset corrected by {[round(new[a] - old[a], 3) for a in range(3)]}")


def model(fbx, target, hands):
    text = fbx.read_text(encoding="latin1")
    mesh = text.split('Model: "Model::Object001", "Mesh" {', 1)[1]
    positions = field(mesh, "Vertices")
    corners = field(mesh, "PolygonVertexIndex", int)
    normals = field(mesh, "Normals")
    uv = field(mesh, "UV")
    uv_indices = field(mesh, "UVIndex", int)
    materials = field(mesh, "Materials", int)
    assert len(corners) == len(uv_indices) == len(materials) * 3 == len(normals) // 3

    weights = [defaultdict(float) for _ in range(len(positions) // 3)]
    original_joints = {}
    pattern = r'Deformer: "SubDeformer::Cluster ([^"]+)", "Cluster" \{(.*?)^    \}'
    for name, cluster in re.findall(pattern, text, re.S | re.M):
        bone = joint(name)
        for index, weight in zip(field(cluster, "Indexes", int), field(cluster, "Weights"), strict=True):
            # The FBX ground bone skins the shoe soles. Remap those vertices
            # to the matching foot instead of pulling them along with the hips.
            target_bone = (17 if positions[3 * index] >= 0 else 21) if name == "root ground" else bone
            weights[index][target_bone] += weight
        if name != "root ground" and "finger" not in name and (bone != 5 or name.endswith("neck upper")):
            original_joints[bone] = field(cluster, "TransformLink")[12:15]

    # Average FBX weights at coincident control points. UV/material and normal
    # splits should keep their distinct attributes but deform together.
    coincident = defaultdict(list)
    for index in range(len(weights)):
        coincident[tuple(round(v, 3) for v in positions[index * 3:index * 3 + 3])].append(index)
    for indices in coincident.values():
        blended = defaultdict(float)
        for index in indices:
            for bone, value in weights[index].items():
                blended[bone] += value / len(indices)
        for index in indices:
            weights[index] = blended

    hip = target[1]["world"]
    width = [(0.0, 0.0)] + [
        (original_joints[i][0], target[i]["world"][0]) for i in (7, 8, 9)]
    height_anchors = [(0.0, 0.18)] + [
        (original_joints[i][1], target[i]["world"][1]) for i in (16, 15, 1, 8, 5)]
    height_anchors.append((72.0, 18.6))
    vertices = bytearray()
    skin = bytearray()
    index_by_normal = {}
    faces = [[] for _ in range(5)]
    for triangle, material in enumerate(materials):
        face = []
        for corner in range(3 * triangle, 3 * triangle + 3):
            source_index = corners[corner]
            assert (source_index < 0) == (corner % 3 == 2)
            if source_index < 0:
                source_index = -source_index - 1
            nx, ny, nz = normals[3 * corner:3 * corner + 3]
            key = (source_index, round(nx, 5), round(ny, 5), round(nz, 5))
            if key not in index_by_normal:
                index_by_normal[key] = len(skin) // 4
                x, y, z = positions[3 * source_index:3 * source_index + 3]
                influences = weights[source_index] or {1: 1.0}
                bone, amount = fit_skin(influences, target, x, z)
                shoulder, elbow = (7, 8) if x >= 0 else (11, 12)
                depth, height, depth_scale, height_scale = shape_body(
                    x, y, z, original_joints[shoulder], original_joints[elbow])
                # Fit the rest mesh continuously across joints. Moving each
                # vertex independently to its bone's offset tears the seams.
                point = (math.copysign(fit_axis(abs(x), width), x) - hip[0],
                         fit_axis(height, height_anchors) - hip[1], depth * 0.215 - hip[2])
                point, width_scale = narrow(point, target)
                normal = (nx / width_scale, nz / height_scale, ny / depth_scale)
                normal_length = math.hypot(*normal) or 1.0
                # The PS3 chunk stores position and normal as separate float4s.
                vertices.extend(struct.pack(">8f", *point, 1.0, *(c / normal_length for c in normal), 1.0))
                skin.extend((bone, amount, bone, amount))
            index = index_by_normal[key]
            u, v = uv[2 * uv_indices[corner]:2 * uv_indices[corner] + 2]
            face.append((index, round(u * 1024), round((1 - v) * 1024)))
        # Swapping Y and Z to match the game reverses winding.
        faces[material].append((face[0], face[2], face[1]))

    fit_equipment_cuffs(vertices, skin, faces, target, hands)
    polygons = bytearray.fromhex("132500047f7f7fff7f7f7fff")
    strip_count = 0
    for material, triangles in enumerate(faces):
        if not triangles:
            continue
        strips = list(make_strips(triangles))
        strip_count += len(strips)
        assert sum(len(strip) - 2 for strip in strips) == len(triangles)
        payload = bytearray(struct.pack(">H", len(strips)))
        for strip in strips:
            payload.extend(struct.pack(">h", len(strip)))
            for corner in strip:
                payload.extend(struct.pack(">Hhh", *corner))
        polygons.extend(struct.pack(">BBHBBH", 8, 0x34, 0x4000 | material, 66, 2, len(payload) // 2))
        polygons.extend(payload)
    polygons.extend(b"\xff\0\0\0")

    count = len(skin) // 4
    payload = bytearray(b"".join(node["raw"] for node in target))
    def add(data, align=4):
        payload.extend(bytes(-len(payload) % align))
        offset = len(payload)
        payload.extend(data)
        return offset

    xyz = [struct.unpack_from(">3f", vertices, i * 32) for i in range(count)]
    center = [(min(v[a] for v in xyz) + max(v[a] for v in xyz)) / 2 for a in range(3)]
    radius = max(math.dist(center, v) for v in xyz)
    geometry = add(struct.pack(">II4f", 0, 0, *center, -radius))
    header = bytearray(64)
    struct.pack_into(">BBHHH", header, 0, 0x33, 0, (64 + len(vertices)) // 4 - 1, 0, count)
    vertex_offset = add(header + vertices + bytes.fromhex("ff000000"), 16)
    polygon_offset = add(polygons)
    struct.pack_into(">II", payload, geometry, vertex_offset, polygon_offset)
    for index, node in enumerate(target):
        assert (index == 1) == (not U(node["raw"], 0) & 8)
        struct.pack_into(">I", payload, index * 52 + 4, geometry if index == 1 else 0xffffffff)
        for field_offset, link in ((44, node["child"]), (48, node["sib"])):
            struct.pack_into(">I", payload, index * 52 + field_offset, 0xffffffff if link is None else link * 52)

    names = [f"cj{i:02}".encode() for i in range(5)]
    texlist = add(bytes(8))
    entries = add(bytes(12 * len(names)))
    struct.pack_into(">II", payload, texlist, entries, len(names))
    for i, name in enumerate(names):
        string = add(name + bytes(1))
        struct.pack_into("<I", payload, entries + 12 * i, string)
    payload.extend(bytes(-len(payload) % 4))
    body = b"MDL\xbc" + struct.pack(">HHII", 16, 22, texlist, 0) + payload
    table = bytearray(b"SKIN" + P(0))
    for node in range(1, 22):
        table.extend(P(3 if node == 1 else 1) + P(0))
        if node == 1:
            table.extend(P(count) + skin)
    table.extend(P(0xffffffff))

    expression = bytearray(struct.pack(">II", 8, len(names)) + bytes(12 * len(names)))
    for i, name in enumerate(names):
        struct.pack_into("<I", expression, 8 + 12 * i, len(expression))
        expression.extend(name + bytes(1))
    expression.extend(bytes(-len(expression) % 4))
    expression = b"MDL\x13" + struct.pack(">HHII", 16, 0, 0, 0xffffffff) + expression
    out = b"".join(P(len(block)) + block for block in (table, body, expression, expression)) + P(0xffffffff)
    assert len(out) < 0x30000
    print(f"{count} vertices, {len(materials)} triangles in {strip_count} strips, bounds={center!r} radius={radius:.2f}")
    return out


TEXTURES = ("upper body.png", "head.png", "shoes.png", "legs.png", None, "head.png")
MIP_BYTES = sum(max(1, ((256 >> level) + 3) // 4) ** 2 * 8 for level in range(8))


# The GTA textures are dark and the game lights each vertex, so the dense CJ
# mesh reads darker than the native characters. Lift the darks (gamma, ~20%
# on midtones) without clipping the white tank top.
BRIGHTEN_GAMMA = 0.7


def brighten(image):
    table = [round(255 * (i / 255) ** BRIGHTEN_GAMMA) for i in range(256)]
    return image.point(table * 3)


def blank_skeleton(model_data):
    """Zero the 22 player joint records copied from pl01.arc (block 1 = MDL)."""
    out = bytearray(model_data)
    at = 0
    for block in range(1):
        at += 4 + U(out, at)
    assert out[at + 4:at + 7] == b"MDL" and H(out, at + 4 + 6) == 22
    root = at + 4 + 16 + U(out, at + 4 + 12)
    out[root:root + 22 * 52] = bytes(22 * 52)
    return bytes(out)


def main():
    args = sys.argv[1:]
    arc = None
    if "--arc" in args:
        k = args.index("--arc"); arc = Path(args[k + 1]); del args[k:k + 2]
    fbx_dir, system, output = map(Path, args)
    chris = resources(system / "pl01.arc")
    target = bytearray(next(block for block in parts(player(chris)[0]) if block[:3] == b"MDL" and H(block, 6) == 22))
    # Keep Chris's joint positions, with unit scale on the imported model.
    target_root = 16 + U(target, 12)
    for index in range(22):
        struct.pack_into(">3f", target, target_root + index * 52 + 32, 1, 1, 1)
    source = next(fbx_dir.glob("*.FBX"))
    model_data = model(source, rig(target), resources(system / "pl00w00.arc"))
    tex_template = next(data for _, kind, *_, data in chris if kind == 0x241f5deb)
    assert len(tex_template) == 48 + MIP_BYTES
    textures = []
    for filename in TEXTURES:
        image = Image.open(source.parent / filename).convert("RGB") if filename else Image.new("RGB", (4, 4), (150, 150, 150))
        if filename:
            image = brighten(image)
        textures.append(bytes(texture_record(tex_template, image, tex_template[:48])[48:]))
    blob = bytearray(b"CVCJ" + P(1) + P(len(model_data)) + blank_skeleton(model_data) + P(len(textures)) + P(MIP_BYTES))
    for data in textures:
        assert len(data) == MIP_BYTES
        blob += data
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(blob)
    print(f"{output}: {len(blob)} bytes")
    if arc:
        # Reference archive with the game data spliced in, for comparison only. Never commit it.
        region = system.parent.name.encode()
        prefix = b"biocv_tmp\\" + region + b"\\system\\"
        _, motion, other = player(chris)
        records = [(prefix + b"cvskin33", 0x74afe18c, b"".join(P(len(block)) + block for block in (model_data, motion, other)))]
        donor_prefix, texture_prefix = prefix + b"pl01", prefix + b"cj33"
        dds = next(data for _, kind, *_, data in chris if kind == 0x6505b384).replace(donor_prefix, texture_prefix)
        script = bytearray(b"SCRA" + struct.pack(">HH", 8, 7))
        for i, data in enumerate(textures):
            name = texture_prefix + f"\\tex{i:04}_BM".encode()
            records.append((name, 0x241f5deb, tex_template[:48] + data))
            script.extend(struct.pack(">II", 0x241f5deb, zlib.crc32(name) ^ 0xffffffff))
        script.extend(struct.pack(">II", 0x6505b384, zlib.crc32(texture_prefix) ^ 0xffffffff))
        records.extend(((texture_prefix, 0x6505b384, dds), (texture_prefix + b"_tex", 0x73850d05, script)))
        archive(records, arc)


if __name__ == "__main__":
    main()
