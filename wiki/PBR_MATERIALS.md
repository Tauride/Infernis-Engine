# Infernis Engine PBR materials

Infernis Engine provides a metallic/roughness PBR path for the R4/DX11 renderer while keeping legacy X-Ray materials unchanged.

## Enabling PBR

Open the base texture's `.thm` metadata and select the material type `Infernis Engine -> PBR`. The texture must use a bump map. The renderer then compiles a dedicated `USE_PBR` shader variant and marks the material in the G-buffer so sun, local lights, environment lighting, and the combine pass all use the PBR path.

After changing shader source, delete `shaders_cache` before launching the game.

## Texture set

For a base texture named `material.dds`, the PBR set is:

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

## Debug views

The console variable `r4_pbr_debug_view` switches what the DX10/DX11 renderers show while PBR rendering is enabled (`[shader_extensions] enable_pbr_rendering`). Switching the view works at run time: no shader edit and no `shaders_cache` cleanup. It is not saved to `user.ltx`, so the next start shows the game's picture again.

| Value | Picture |
| --- | --- |
| `lit` | the game's picture (default) |
| `base_color` | base color as stored in the G-buffer |
| `normal` | view-space normal, remapped from `[-1,1]` to `[0,1]` |
| `roughness` | roughness, gray |
| `metallic` | metallic, gray |
| `ao` | hemisphere light multiplied by the material AO, gray |
| `diffuse` | lit, PBR materials with their diffuse lobe only |
| `specular` | lit, PBR materials with their specular lobe only |
| `material` | green where the material is PBR, magenta where it is legacy |

`base_color`, `normal`, `roughness`, `metallic`, `ao` and `material` are the G-buffer views. They cover every pixel, legacy materials included (those have metallic `0` and a roughness derived from their gloss); fog is not applied and the sky stays. `diffuse` and `specular` change PBR materials only: sun, local lights and ambient lighting keep one lobe, legacy materials stay as they are. The G-buffer views are written without tone mapping, but bloom and the later image passes still apply to them; `diffuse` and `specular` are tone mapped like the game's picture. Read the views as relations, not as exact values.

The autotest scenario `tests/autotest/pbr_reference.cfg` (run with `tests\autotest\run_pbr_reference.ps1`) takes a picture of twelve reference materials in each view.
