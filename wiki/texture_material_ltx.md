# Texture material sidecar LTX

Infernis Engine can load runtime texture-material properties from a plain-text
LTX file placed beside the texture. The sidecar uses the same relative path and
base name as the texture:

```text
gamedata/textures/act/brick.dds
gamedata/textures/act/brick.thm
gamedata/textures/act/brick.ltx
```

The engine loads THM data first and then applies LTX values. Consequently, an
LTX key overrides the matching THM property while omitted keys keep their THM
values. A complete LTX can also be used without a THM.

```ini
[texture]
type = image

; oren_nayar_blin / blin_phong / phong_metal / metal_oren_nayar / pbr
material = pbr
material_weight = 0.0

detail_texture = detail\detail_grnd_grass
detail_scale = 1.0
detail_diffuse = true
detail_bump = false

; none / use / parallax
bump_mode = parallax
bump_texture = act\brick_bump
```

All keys are optional. The supported `type` values are `image`, `cube_map`,
`bump_map`, `normal_map`, and `terrain`. Runtime rendering descriptors are
created for image, terrain, and normal-map entries, matching existing THM
behaviour.

An empty or unrelated LTX file is ignored unless it contains a `[texture]`
or a `[material]` section. `[texture_material]` is accepted as a compatibility
alias of `[texture]`.

## The `[material]` section

A `[material]` section with `version = 2` makes the texture a version 2 PBR
material: its own normal and surface textures and per-material scalars, drawn
by the DX11 renderer with PBR rendering on.

```ini
[material]
version = 2
shading_model = default     ; only "default" so far
alpha_mode = opaque         ; opaque / test

normal = act\brick_n        ; R normal X, G normal Y
surface = act\brick_orm     ; R AO, G roughness, B metallic, A specular level

base_color_tint = 1.0, 1.0, 1.0
roughness_scale = 1.0
metallic_scale = 1.0
specular = 0.5
normal_strength = 1.0
ao_strength = 1.0
```

The keys, their defaults, what they select and where such a material is drawn
are described in [PBR_MATERIALS.md](PBR_MATERIALS.md).

The section can stand alone or beside `[texture]`. On the DX11 renderer with
PBR rendering on it replaces what `[texture]` and the THM say about bump,
parallax and detail textures of that texture; elsewhere those keep applying.
A sidecar with only a `[material]` section and no `surface` texture, for a
texture without a THM, also gives the texture a legacy material derived from
the scalars for the renderers that do not draw version 2 materials.

Keys of the planned format that the engine does not use yet are accepted and
ignored: `two_sided`, `height`, `parallax`, `height_scale`, `emissive`,
`emissive_intensity`, `detail`, `detail_scale`, and the `[material_source]`
section (kept for the material editor).
