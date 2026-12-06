"""Builds the addon pack of the PBR reference scenario (pbr_reference.cfg).

    python make_pbr_reference.py <game folder> <pack folder>

The pack holds twelve reference materials: dielectric and metal, rough and smooth, at a dark, a middle and a light
base colour. Each comes twice: in PBR layout 1 (a base colour, a `_bump` with height and normal, a `_bump#` with
metallic, roughness and AO, and a sidecar LTX with `material = pbr`) and as a version 2 material (`[material]` in
the sidecar, a BC5 `_n` normal and a BC7 `_orm` surface texture). Six more version 2 materials each check one
thing (EXTRAS). Each material is on a copy of the game's closed barrel (dynamics\balon\bochka_close_1.ogf, read
from the game folder, its texture name replaced), spawned by the scenario as a physic object pinned in place.
The pack also puts a version 2 sidecar next to four textures of Zaton's static geometry (STATIC), and turns PBR
rendering on for the run.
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


def dds_dx10(dxgi_format, block):
    """A block-compressed DDS with the DX10 header, every 4x4 block the same, with its mip chain."""
    mips = SIZE.bit_length()
    header = struct.pack("<4s7I44x", b"DDS ", 124, 0xA1007, SIZE, SIZE, len(block) * (SIZE // 4) ** 2, 0, mips)
    header += struct.pack("<2I4s5I", 32, 0x4, b"DX10", 0, 0, 0, 0, 0)
    header += struct.pack("<5I", 0x401008, 0, 0, 0, 0)
    header += struct.pack("<5I", dxgi_format, 3, 0, 1, 0)  # format, 2D texture, misc, array size, misc 2
    return header + b"".join(block * (max((SIZE >> m) // 4, 1) ** 2) for m in range(mips))


def bc4_block(value):
    return bytes((value, value, 0, 0, 0, 0, 0, 0))  # both ends the value, every index the first end


def dds_bc4(r):
    return dds_dx10(80, bc4_block(r))  # DXGI_FORMAT_BC4_UNORM


def dds_bc5(r, g):
    return dds_dx10(83, bc4_block(r) + bc4_block(g))  # DXGI_FORMAT_BC5_UNORM


def dds_bc7(r, g, b, a):
    """One colour as BC7 mode 6 blocks: 7 bits a channel plus one low bit shared by the four channels, so each
    channel is within 1/255 of the colour."""
    def seven(v, low):
        return min(max(v - low + 1, 0) // 2, 127)

    low = min((0, 1), key=lambda p: max(abs(seven(v, p) * 2 + p - v) for v in (r, g, b, a)))
    bits = 1 << 6  # mode 6
    at = 7
    for v in (r, g, b, a):
        for _ in range(2):  # both ends
            bits |= seven(v, low) << at
            at += 7
    bits |= (low | low << 1) << at  # the low bit of each end; the indices after them stay 0
    return dds_dx10(98, bits.to_bytes(16, "little"))  # DXGI_FORMAT_BC7_UNORM


def byte(value):
    return int(round(value * 255))


# Version 2 materials that each check one thing; every one is the rough mid-grey dielectric unless it says so.
# name: (base colour byte, _n as (x, y) bytes or None, _orm as a DDS or None, extra [material] lines)
EXTRAS = {
    "no_normal": (128, None, dds_bc7(255, byte(0.8), 0, 255), ""),  # no normal map
    # no textures but the base: a white base tinted to mid-grey, a smooth metal from the scalars
    "constants": (255, None, None, "base_color_tint = 0.502, 0.502, 0.502\nroughness_scale = 0.2\n"
                                   "metallic_scale = 1.0\n"),
    "bc4": (128, (128, 128), dds_bc4(128), ""),  # a BC4 surface: AO 0.5, roughness and metallic 0
    "specular": (128, (128, 128), dds_bc7(255, byte(0.2), 0, 255), "specular = 1.0\n"),  # smooth, 8% reflectance
    "alpha_test": (128, (128, 128), dds_bc7(255, byte(0.8), 0, 255), "alpha_mode = test\n"),
    "tilted": (128, (191, 128), dds_bc7(255, byte(0.8), 0, 255), ""),  # the normal leans along the tangent
}

# Version 2 sidecars for textures of Zaton's static geometry: scalars only, the textures stay the game's. Near the
# start place: the boulders (a smooth metal, so the debug views tell them from their legacy look), the bark of a
# static tree and of the pines that sway (the tree shaders). Further off, a wooden pier with lightmaps (a metal).
STATIC = {
    "grnd\\grnd_rocks_06": "roughness_scale = 0.35\nmetallic_scale = 1.0\n",
    "trees\\trees_bark_a_02": "roughness_scale = 0.9\n",
    "trees\\trees_bark_sosna_01": "roughness_scale = 0.9\n",
    "wood\\wood_collect": "roughness_scale = 0.5\nmetallic_scale = 1.0\n",
}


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

    def material_v2(name, tone, normal, surface, lines):
        texture = "pbr_ref\\" + name
        base = os.path.join(pack, "textures", "pbr_ref", name)
        write(base + ".dds", dds(tone, tone, tone, 255))
        ltx = "[material]\nversion = 2\n"
        if normal:
            write(base + "_n.dds", dds_bc5(*normal))  # R normal X, G normal Y
            ltx += f"normal = {texture}_n\n"
        if surface:
            write(base + "_orm.dds", surface)  # R ambient occlusion, G roughness, B metallic, A specular level
            ltx += f"surface = {texture}_orm\n"
        write(base + ".ltx", ltx + lines)
        write(os.path.join(pack, "meshes", "dynamics", "pbr_ref", name + ".ogf"), retexture(barrel, texture))
        sections.append(f"[pbr_ref_{name}]:physic_object\n"
                        f"visual = dynamics\\pbr_ref\\{name}.ogf\nfixed_bones = barrel\n")

    for name, metallic, roughness, tone in MATERIALS:
        material_v2("v2_" + name, tone, (128, 128), dds_bc7(255, byte(roughness), byte(metallic), 255), "")
    for name, (tone, normal, surface, lines) in EXTRAS.items():
        material_v2("x_" + name, tone, normal, surface, lines)
    for texture, lines in STATIC.items():
        write(os.path.join(pack, "textures", texture + ".ltx"), "[material]\nversion = 2\n" + lines)
    write(os.path.join(pack, "configs", "models", "mod_dynamic_objects_pbr_reference.ltx"), "\n".join(sections))
    write(os.path.join(pack, "configs", "infernis_engine", "mod_engine_external_pbr_reference.ltx"),
          "[!shader_extensions]\nenable_pbr_rendering = true\n")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
