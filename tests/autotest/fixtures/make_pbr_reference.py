"""Builds the addon pack of the PBR reference scenario (pbr_reference.cfg).

    python make_pbr_reference.py <game folder> <pack folder>

The pack holds twelve reference materials in today's PBR layout (a base colour, a `_bump` with height and normal,
a `_bump#` with metallic, roughness and AO, and a sidecar LTX with `material = pbr`): dielectric and metal, rough
and smooth, at a dark, a middle and a light base colour. Each is on a copy of the game's closed barrel
(dynamics\balon\bochka_close_1.ogf, read from the game folder, its texture name replaced), spawned by the
scenario as a physic object pinned in place. The pack also turns PBR rendering on for the run.
"""
import os
import struct
import sys

BARREL = r"meshes\dynamics\balon\bochka_close_1.ogf"
MARKER = "pbr_reference_pack.txt"  # run_pbr_reference.ps1 removes a leftover pack only if it has this file
SIZE = 16  # the textures are one colour each

# (name, metallic, roughness, base colour as an sRGB byte)
KINDS = (("di", 0.0), ("me", 1.0))
ROUGH = (("ro", 0.8), ("sm", 0.2))
TONES = (("dk", 60), ("md", 128), ("lt", 215))
MATERIALS = [(f"{k}_{r}_{t}", metallic, roughness, tone)
             for k, metallic in KINDS for r, roughness in ROUGH for t, tone in TONES]


def dds(r, g, b, a):
    """An uncompressed A8R8G8B8 DDS of one colour, with its mip chain."""
    mips = SIZE.bit_length()
    header = struct.pack("<4s7I44x", b"DDS ", 124, 0x2100F, SIZE, SIZE, SIZE * 4, 0, mips)  # caps, h, w, pitch, mips
    header += struct.pack("<2I4s5I", 32, 0x41, b"\0\0\0\0", 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000)
    header += struct.pack("<5I", 0x401008, 0, 0, 0, 0)
    pixel = bytes((b, g, r, a))
    return header + b"".join(pixel * (max(SIZE >> m, 1) ** 2) for m in range(mips))


def byte(value):
    return int(round(value * 255))


def chunks(data):
    at = 0
    while at + 8 <= len(data):
        ident, size = struct.unpack_from("<II", data, at)
        yield ident, data[at + 8:at + 8 + size]
        at += 8 + size


def retexture(ogf, texture):
    """The model with every texture name replaced (OGF chunk 2, also in the child meshes of chunk 9)."""
    out = b""
    for ident, body in chunks(ogf):
        if ident == 2:
            shader = body.split(b"\0")[1]
            body = texture.encode("ascii") + b"\0" + shader + b"\0"
        elif ident == 9:
            body = b"".join(struct.pack("<II", i, len(child)) + child
                            for i, child in ((i, retexture(c, texture)) for i, c in chunks(body)))
        out += struct.pack("<II", ident, len(body)) + body
    return out


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data if isinstance(data, bytes) else data.encode("ascii"))


def main(game, pack):
    with open(os.path.join(game, "gamedata", BARREL), "rb") as f:
        barrel = f.read()
    write(os.path.join(pack, MARKER), "Made by tests/autotest/fixtures/make_pbr_reference.py for one test run.\n")
    sections = []
    for name, metallic, roughness, tone in MATERIALS:
        texture = "pbr_ref\\" + name
        base = os.path.join(pack, "textures", "pbr_ref", name)
        write(base + ".dds", dds(tone, tone, tone, 255))
        # _bump: R height, B normal Y, A normal X (a flat normal); G is the legacy normal payload
        write(base + "_bump.dds", dds(128, 128, 128, 128))
        # _bump#: R metallic, G roughness, B reserved, A ambient occlusion
        write(base + "_bump#.dds", dds(byte(metallic), byte(roughness), 0, 255))
        write(base + ".ltx", "[texture]\ntype = image\nmaterial = pbr\n"
                             f"bump_mode = use\nbump_texture = {texture}_bump\n")
        write(os.path.join(pack, "meshes", "dynamics", "pbr_ref", name + ".ogf"), retexture(barrel, texture))
        sections.append(f"[pbr_ref_{name}]:physic_object\n"
                        f"visual = dynamics\\pbr_ref\\{name}.ogf\nfixed_bones = barrel\n")
    write(os.path.join(pack, "configs", "models", "mod_dynamic_objects_pbr_reference.ltx"), "\n".join(sections))
    write(os.path.join(pack, "configs", "infernis_engine", "mod_engine_external_pbr_reference.ltx"),
          "[!shader_extensions]\nenable_pbr_rendering = true\n")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
