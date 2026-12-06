# Infernis Engine PBR materials

Infernis Engine provides a metallic/roughness PBR path for the R4/DX11 renderer while keeping legacy X-Ray materials unchanged.

PBR rendering as a whole is switched by `[shader_extensions] enable_pbr_rendering`. A base texture becomes a PBR material in one of two ways:

- a **version 2 material**: a `[material]` section in the texture's sidecar LTX, with its own normal and surface textures and per-material scalars. This is the format new materials should use;
- **layout 1**: the material type `PBR` in the `.thm` or `material = pbr` in the sidecar's `[texture]` section, with the data packed into the X-Ray bump pair. It keeps working and keeps its look.

A texture with both is drawn as the version 2 material. Anything else is a legacy X-Ray material.

After changing shader source, delete `shaders_cache` before launching the game.

## Version 2 materials

The material lives in the sidecar LTX next to the base texture (see [texture_material_ltx.md](texture_material_ltx.md) for the file itself). Models and levels keep referring to the base texture by name.

```ini
; gamedata/textures/act/brick.ltx
[material]
version = 2
shading_model = default     ; only "default" so far
alpha_mode = opaque         ; opaque / test

normal = act\brick_n        ; optional
surface = act\brick_orm     ; optional

base_color_tint = 1.0, 1.0, 1.0
roughness_scale = 1.0
metallic_scale = 1.0
specular = 0.5
normal_strength = 1.0
ao_strength = 1.0
```

Every key but `version` is optional. `version = 2` selects this path; a `[material]` section with another version is ignored with a log message.

### Textures

| Slot | Suggested suffix | Channels | Formats |
| --- | --- | --- | --- |
| base colour (the texture itself) | none | RGB colour, A opacity | as before |
| `normal` | `_n` | R normal X, G normal Y; Z is rebuilt in the shader | BC5; any format with X in red and Y in green |
| `surface` | `_orm` | R ambient occlusion, G roughness, B metallic, A specular level | BC7; BC1/BC3 or uncompressed work too |

The DX11 texture loader reads BC4, BC5 and BC7 DDS files (with the DX10 header) as it is; the reference scenario below loads all three. The R, G, B order of the surface texture matches the ORM packing of glTF and Unreal. Normal and surface textures are data: no gamma correction when they are made.

A material without `normal` has a flat normal. A material without `surface` takes its values from the scalars alone.

### Scalars

| Key | Meaning | Default |
| --- | --- | --- |
| `base_color_tint` | multiplies the base colour | `1, 1, 1` |
| `roughness_scale` | multiplies the roughness of the surface texture | `1`; without a surface texture it is the roughness, default `0.6` |
| `metallic_scale` | multiplies the metallic of the surface texture | `1`; without a surface texture it is the metallic, default `0` |
| `specular` | multiplies the specular level of the surface texture (alpha). `0.5` means the usual 4% reflectance of a dielectric, `1` means 8% | `0.5` |
| `normal_strength` | scales the tilt of the normal map; `0` is flat | `1` |
| `ao_strength` | how much of the surface texture's AO is applied; `0` ignores it | `1` |

A surface texture without an alpha channel reads as alpha 1, so `specular = 0.5` gives the usual 4%. A texture that carries a specular level in alpha wants `specular = 1`.

The scalars are shader constants bound per texture, the way the detail-texture scale is. A new value needs no shader recompile; it is read when the texture descriptions are loaded (game start, level load).

### What a material selects

The presence of `normal` and of `surface` selects one of four variants of the G-buffer shader, compiled on first use. `alpha_mode = test` adds alpha test (by the base texture's alpha) to the G-buffer pass of a surface whose engine shader is opaque; the shadow the surface casts still follows its engine shader. `opaque` does not take the alpha test off a surface whose engine shader has it.

### Where it applies

Version 2 materials are drawn on what goes through the `deffer_base` pixel shaders: static level geometry (with or without lightmaps), dynamic objects, skinned models and tree trunks and branches, opaque or alpha-tested, on the DX11 renderer with PBR rendering on.

- Detail textures, steep parallax and tessellation of the surface are not applied to a version 2 material yet: it is drawn without them.
- Terrain, grass (detail objects), and everything drawn outside the G-buffer (glass, water, particles, other transparent or forward shaders) ignore the `[material]` section: the texture is drawn there as the legacy material it otherwise is.
- With PBR rendering off, and on the DX9 and DX10 renderers, the section does not change how the texture is drawn. A texture described by nothing else (no `.thm`, no `[texture]` section) and without a `surface` texture gets its legacy material from the scalars: metal for `metallic_scale` of 0.5 and more, otherwise shinier the smoother it is. The tint and the material's textures are not used there.
- One base texture has one material.

### Keys of later stages

These keys of the planned format are accepted and ignored for now, so a sidecar can already carry them: `two_sided`, `height`, `parallax`, `height_scale`, `emissive`, `emissive_intensity`, `detail`, `detail_scale`, and the whole `[material_source]` section. A `shading_model` other than `default`, or `alpha_mode = blend`, is logged and drawn as `default` / `opaque`.

## Layout 1 texture set

Open the base texture's `.thm` metadata and select the material type `Infernis Engine -> PBR` (or write `material = pbr` in the sidecar's `[texture]` section). The texture must use a bump map. Metallic, roughness and AO come from the textures; the specular level is always 4%.

For a base texture named `material.dds`, the layout 1 set is:

| Texture | Channel | Data |
| --- | --- | --- |
| `material.dds` | RGB | Albedo/base color |
| `material_bump.dds` | R | Height |
| `material_bump.dds` | G | Legacy normal payload; not sampled by the PBR reconstruction |
| `material_bump.dds` | A | Normal X |
| `material_bump.dds` | B | Normal Y |
| `material_bump#.dds` | R | Metallic |
| `material_bump#.dds` | G | Roughness |
| `material_bump#.dds` | B | Reserved for future use |
| `material_bump#.dds` | A | Ambient occlusion |

Normal Z is reconstructed in the shader. Albedo is color data; normal, height, metallic, roughness, and AO are data textures and must not receive an additional artistic gamma correction during packing.

## Value conventions

- Metallic: `0` for dielectrics and `1` for conductors. Avoid arbitrary gray values unless the surface intentionally blends two material types.
- Roughness: `0` is mirror-smooth and `1` is fully rough. The renderer applies a small minimum and geometric specular anti-aliasing for stability.
- AO: `1` is unoccluded and `0` is fully occluded. AO affects indirect lighting; it is not a replacement for direct-light shadows.
- Metal base color represents colored normal-incidence reflectance (F0). Very dark metallic Albedo produces a physically dark metal because metals have no diffuse fallback.

## Production lighting path

- GGX/Trowbridge-Reitz distribution with Smith visibility and Schlick Fresnel.
- Separate calibrated sun, local-light, and ambient energy scales.
- Diffuse IBL from the `env_s0`/`env_s1` environment cubemaps, specular IBL from the full sky cubemaps `sky_s0`/`sky_s1`.
- Roughness-selected cubemap mips across the real mip range of the sky cubemap.
- Multiple-scattering energy compensation for rough GGX surfaces.
- Legacy materials continue through the original X-Ray lighting path.

## G-buffer

With PBR rendering on, the DX11 G-buffer has one more 8-bit target after the stock ones ("Material A"): metallic, material AO, specular level, and the shading model id (low four bits of alpha) with four flag bits. Id `0` is a legacy pixel, `1` the default lit model; every shader that does not know about the target writes `0`. The position target holds the legacy material and the hemisphere sky visibility for every pixel, PBR or not. Material AO is kept apart from sky visibility; both dim the ambient light.

With PBR rendering off the target is not created and every shader compiles as it did without it. The target costs 4 bytes per pixel (times the MSAA sample count).

## Debug views

The console variable `r4_pbr_debug_view` switches what the DX10/DX11 renderers show while PBR rendering is enabled (`[shader_extensions] enable_pbr_rendering`). Switching the view works at run time: no shader edit and no `shaders_cache` cleanup. It is not saved to `user.ltx`, so the next start shows the game's picture again.

| Value | Picture |
| --- | --- |
| `lit` | the game's picture (default) |
| `base_color` | base color as stored in the G-buffer |
| `normal` | view-space normal, remapped from `[-1,1]` to `[0,1]` |
| `roughness` | roughness, gray |
| `metallic` | metallic, gray |
| `ao` | material AO, gray (legacy materials: white) |
| `diffuse` | lit, PBR materials with their diffuse lobe only |
| `specular` | lit, PBR materials with their specular lobe only |
| `material` | the shading model: magenta for legacy, green for the default lit model |
| `specular_level` | specular level, gray; `0.5` is the usual 4% (legacy materials: `0.5`) |

`base_color`, `normal`, `roughness`, `metallic`, `ao`, `material` and `specular_level` are the G-buffer views. They cover every pixel, legacy materials included (those have metallic `0` and a roughness derived from their gloss); fog is not applied and the sky stays. `diffuse` and `specular` change PBR materials only: sun, local lights and ambient lighting keep one lobe, legacy materials stay as they are. The G-buffer views are written without tone mapping, but bloom and the later image passes still apply to them; `diffuse` and `specular` are tone mapped like the game's picture. Read the views as relations, not as exact values.

The autotest scenario `tests/autotest/pbr_reference.cfg` (run with `tests\autotest\run_pbr_reference.ps1`) takes a picture in each view of twelve reference materials in layout 1, of the same twelve as version 2 materials, of six version 2 materials that each check one feature, and of static level geometry with version 2 sidecars.

Rain, DX11 renderer: the pass that makes surfaces wet under rain lowers the roughness of a PBR pixel (a fully wet one keeps a fifth of it) and darkens its base color less the more metallic it is. A legacy pixel gets its gloss raised and its color darkened, as before. `tests/autotest/pbr_rain.cfg` takes the pictures (`run_pbr_reference.ps1 -Scenario pbr_rain.cfg`).
