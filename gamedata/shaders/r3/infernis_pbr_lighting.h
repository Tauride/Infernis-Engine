#ifndef INFERNIS_PBR_LIGHTING_H
#define INFERNIS_PBR_LIGHTING_H

// ============================================================
// Infernis Engine - Base PBR lighting
//
// Metallic / Roughness workflow
// GGX NDF
// Smith geometry
// Fresnel-Schlick
//
// Adapted for the classic X-Ray deferred lighting pipeline.
// ============================================================

static const float IE_PBR_EPSILON = 0.00001f;

// Infernis PBR Stage 2.9:
// keep analytical highlights finite for the classic X-Ray HDR pipeline and
// use physically normalized Lambert/GGX lobes.
static const float IE_PBR_MIN_ROUGHNESS = 0.08f;
static const float IE_PBR_INV_PI = 0.31830988618f;

// Infernis PBR Stage 2.10:
// A near-zero roughness GGX lobe can exceed the useful range of the classic
// X-Ray FP16 accumulator by several orders of magnitude. Preserve the lobe
// shape, but reject only its extreme analytical peak before Fresnel tinting.
//
// Infernis PBR Stage 2.11:
// Directional sun and local lights use different radiance scales in X-Ray.
// Keep the proven local-light response, but calibrate the sun independently so
// a low-roughness metal cannot saturate the complete weapon into white.
static const float IE_PBR_LOCAL_SPECULAR_LIMIT = 2.0f;
static const float IE_PBR_SUN_SPECULAR_LIMIT = 0.25f;

// Infernis PBR Stage 2.12:
// Screen-space normal variance is converted into an additional squared
// roughness term. The conservative cap stabilizes sub-pixel bump highlights
// without turning genuinely smooth metal into a uniformly matte material.
static const float IE_PBR_SPECULAR_AA_STRENGTH = 0.35f;
static const float IE_PBR_SPECULAR_AA_MAX_VARIANCE = 0.10f;

// Local rough-conductor energy compensation.
// X-Ray's diffuse bridge presents dielectric Albedo in its established
// display domain, while metallic=1 removes that whole lobe and leaves only a
// sparse single-scatter GGX sample.  Restore the low-frequency part of rough
// conductor reflection at the BRDF split itself, using presented F0 rather
// than reintroducing dielectric diffuse Albedo.
// Roughness controls how much of that broad response is available: an
// authored roughness near 0.40 reaches roughly 80% of it, while smooth
// conductors retain their directional GGX character.
static const float IE_PBR_CONDUCTOR_REFERENCE_ROUGHNESS_GAIN = 2.0f;
static const float IE_PBR_LOCAL_CONDUCTOR_ENERGY_STRENGTH = 0.72f;

// x = tan(hudFov/2) / tan(worldFov/2), y = HUD FOV factor, z = viewport near.
uniform float4 ie_pbr_hud_projection_params;

// The engine defines this for every shader from [shader_extensions]
// enable_pbr_rendering.
#ifndef IE_PBR_RENDERING_ENABLED
#define IE_PBR_RENDERING_ENABLED 1
#endif

// The console variable r4_pbr_debug_view. x = the view: 0 lit, 1 base colour,
// 2 normal, 3 roughness, 4 metallic, 5 AO (those five in combine_1.ps),
// 6 diffuse lobe only, 7 specular lobe only, 8 shading model and 9 specular
// level (combine_1.ps).
// y and z = the weights of the
// diffuse and the specular lobe: 1 and 1 unless the view leaves one of them,
// so the lit picture is the same as without them. Shaders built with PBR
// rendering off do not have it and stay as they were.
#if IE_PBR_RENDERING_ENABLED != 0
uniform float4 ie_pbr_debug_view;
#endif

float3 ie_pbr_debug_sum_lobes(float3 diffusePart, float3 specularPart)
{
#if IE_PBR_RENDERING_ENABLED != 0
    return
        diffusePart * ie_pbr_debug_view.y +
        specularPart * ie_pbr_debug_view.z;
#else
    return diffusePart + specularPart;
#endif
}


// ------------------------------------------------------------
// Infernis PBR Stage 2.6: private gamma-to-linear transport.
//
// USE_GAMMA_22 is disabled in the classic shader pack. Enabling it globally
// would also alter every legacy material, so sampled PBR colors own their
// conversion here without touching legacy materials.
//
// Infernis PBR Stage 2.16: separate color and lighting domains.
// Diffuse albedo and the existing environment maps keep their established
// gamma decode. Ldynamic_color is already an HDR light value and must preserve
// values above 1.0; pow(value, 2.2) can otherwise amplify 2.0 into 4.59 and
// 4.0 into 21.1 before the classic FP16 accumulator. Shadow, attenuation, and
// lightmap modulation are linear visibility factors and must not be decoded.
// ------------------------------------------------------------

static const float IE_PBR_GAMMA = 2.2f;
static const float IE_PBR_INV_GAMMA = 0.45454545f;

// Infernis PBR Stage 2.28:
// The classic X-Ray combine/tonemap path keeps diffuse textures and diffuse
// environment lighting in its established presentation domain. A private
// gamma decode without a matching encode crushed rough dielectric materials.
// The bridge is ie_pbr_prepare_diffuse_albedo and ie_pbr_prepare_diffuse_radiance;
// metallic F0 and specular IBL stay linear.

// Infernis PBR Stage 2.29: independent energy calibration.
// The balanced preset trims only the diffuse energy that Stage 2.28 restored.
// Specular remains at the proven Stage 2.24/2.27 response.
static const float IE_PBR_CAL_SUN_DIFFUSE = 0.90f;
static const float IE_PBR_CAL_SUN_SPECULAR = 1.00f;
static const float IE_PBR_CAL_LOCAL_DIFFUSE = 0.80f;
static const float IE_PBR_CAL_LOCAL_SPECULAR = 1.00f;
static const float IE_PBR_CAL_AMBIENT_DIFFUSE = 0.90f;
static const float IE_PBR_CAL_AMBIENT_SPECULAR = 1.00f;

float3 ie_pbr_to_linear(float3 value)
{
    return pow(abs(value), IE_PBR_GAMMA);
}

float ie_pbr_to_linear(float value)
{
    return pow(abs(value), IE_PBR_GAMMA);
}

float3 ie_pbr_prepare_albedo(float3 albedo)
{
    return ie_pbr_to_linear(albedo);
}

float3 ie_pbr_prepare_diffuse_albedo(float3 linearAlbedo)
{
    return pow(
        saturate(linearAlbedo),
        IE_PBR_INV_GAMMA
    );
}

// Environment cubemaps keep the Stage 2.9 transport until their sampler color
// space is validated independently.
float3 ie_pbr_prepare_radiance(float3 radiance)
{
    return ie_pbr_to_linear(radiance);
}

float3 ie_pbr_prepare_specular_radiance(float3 radiance)
{
    // Stage 2.31 verified that the environment cubemap belongs to the linear
    // specular transport path used by the PBR BRDF.
    return ie_pbr_prepare_radiance(radiance);
}

float3 ie_pbr_prepare_diffuse_radiance(float3 radiance)
{
    return max(
        radiance,
        float3(0.0f, 0.0f, 0.0f)
    );
}

// Dynamic sun/local colors already represent radiance and may be HDR.
float3 ie_pbr_prepare_dynamic_radiance(float3 radiance)
{
    return max(
        radiance,
        float3(0.0f, 0.0f, 0.0f)
    );
}

float3 ie_pbr_prepare_light_factor(float3 factor)
{
    return saturate(factor);
}

float ie_pbr_prepare_light_factor(float factor)
{
    return saturate(factor);
}


// ------------------------------------------------------------
// Infernis PBR Stage 2.12: geometric specular anti-aliasing
//
// A normal map can change faster than one screen pixel can represent. GGX then
// sees many near-mirror microfacets and produces temporal sparkle. Fold the
// local normal variance into perceptual roughness while keeping the authored
// texture value as the lower bound.
// ------------------------------------------------------------

float ie_pbr_filter_roughness(
    float3 normal,
    float roughness
)
{
    normal = normalize(normal);
    roughness =
        clamp(
            roughness,
            IE_PBR_MIN_ROUGHNESS,
            1.0f
        );

    float3 normalDx = ddx(normal);
    float3 normalDy = ddy(normal);

    float normalVariance =
        dot(normalDx, normalDx) +
        dot(normalDy, normalDy);

    float kernelRoughness2 =
        min(
            normalVariance * IE_PBR_SPECULAR_AA_STRENGTH,
            IE_PBR_SPECULAR_AA_MAX_VARIANCE
        );

    return
        clamp(
            sqrt(
                roughness * roughness +
                kernelRoughness2
            ),
            IE_PBR_MIN_ROUGHNESS,
            1.0f
        );
}


// ------------------------------------------------------------
// GGX / Trowbridge-Reitz normal distribution
// ------------------------------------------------------------

float ie_pbr_distribution_ggx(
    float NdotH,
    float roughness
)
{
    roughness =
        clamp(
            roughness,
            IE_PBR_MIN_ROUGHNESS,
            1.0f
        );

    float alpha =
        roughness * roughness;

    float alpha2 =
        alpha * alpha;

    float divider =
        NdotH * NdotH *
        (alpha2 - 1.0f) +
        1.0f;

    return
        alpha2 *
        IE_PBR_INV_PI *
        rcp(
            max(
                divider * divider,
                IE_PBR_EPSILON
            )
        );
}


// ------------------------------------------------------------
// Smith / Schlick geometry term
// ------------------------------------------------------------

float ie_pbr_geometry_smith(
    float NdotL,
    float NdotV,
    float roughness
)
{
    float r =
        roughness + 1.0f;

    float k =
        r * r * 0.125f;

    float invK =
        1.0f - k;

    float ggxL =
        rcp(
            max(
                k + NdotL * invK,
                IE_PBR_EPSILON
            )
        );

    float ggxV =
        rcp(
            max(
                k + NdotV * invK,
                IE_PBR_EPSILON
            )
        );

    return
        0.25f *
        ggxL *
        ggxV;
}


// ------------------------------------------------------------
// Fresnel-Schlick
// ------------------------------------------------------------

float3 ie_pbr_fresnel_schlick(
    float3 F0,
    float HdotV
)
{
    float factor =
        pow(
            1.0f - saturate(HdotV),
            5.0f
        );

    return
        F0 +
        (1.0f - F0) * factor;
}

// Specular level is the dielectric reflectance of the material: 0.5 is the
// usual 4%, 1 is 8%. Metals take their reflectance from the base colour.
float3 ie_pbr_resolve_f0(
    float3 albedo,
    float metallic,
    float specularLevel
)
{
    float3 conductorF0 = saturate(albedo);
    float dielectricF0 = 0.08f * saturate(specularLevel);

    float3 F0 =
        lerp(
            float3(dielectricF0, dielectricF0, dielectricF0),
            conductorF0,
            metallic
        );

    return F0;
}

// X-Ray hemi is the large-scale sky visibility that tells outdoors from
// interiors; the G-buffer holds it as the level or the model gave it. A
// conservative floor keeps PBR meshes without an authored hemi lit, without
// letting the full sky light a surface under a solid roof.
float ie_pbr_sky_visibility(float hemi)
{
    static const float IE_PBR_HEMI_VISIBILITY_FLOOR = 0.20f;

    return
        lerp(
            IE_PBR_HEMI_VISIBILITY_FLOOR,
            1.0f,
            saturate(hemi)
        );
}


// ------------------------------------------------------------
// Direct PBR BRDF
//
// N = surface normal
// V = surface -> camera
// L = surface -> light
// ------------------------------------------------------------

// Infernis PBR Stage 2.17:
// Expose the diffuse and GGX/Fresnel lobes independently. Their sum is
// algebraically identical to the previous lerp(diffuse, specular, F) result,
// but the directional-sun path can now isolate either lobe for diagnosis.
void ie_pbr_direct_brdf_lobes(
    float3 albedo,
    float metallic,
    float roughness,
    float specularLevel,
    float3 N,
    float3 V,
    float3 L,
    float directSpecularLimit,
    float localLight,
    out float3 diffuseLobe,
    out float3 specularLobe
)
{
    diffuseLobe = float3(0.0f, 0.0f, 0.0f);
    specularLobe = float3(0.0f, 0.0f, 0.0f);

    metallic = saturate(metallic);

    roughness =
        clamp(
            roughness,
            IE_PBR_MIN_ROUGHNESS,
            1.0f
        );

    float materialRoughness = roughness;
    float localLightWeight = saturate(localLight);

    N = normalize(N);
    V = normalize(V);
    L = normalize(L);

    float NdotL =
        saturate(dot(N, L));

    float NdotV =
        saturate(dot(N, V));

    if (
        NdotL <= IE_PBR_EPSILON ||
        NdotV <= IE_PBR_EPSILON
        )
    {
        return;
    }

    float3 H =
        normalize(L + V);

    float NdotH =
        saturate(dot(N, H));

    float HdotV =
        saturate(dot(H, V));

    float D =
        ie_pbr_distribution_ggx(
            NdotH,
            roughness
        );

    float G =
        ie_pbr_geometry_smith(
            NdotL,
            NdotV,
            roughness
        );

    // Standard dielectric F0. Metals get their F0 from Albedo.
    float3 F0 =
        ie_pbr_resolve_f0(
            albedo,
            metallic,
            specularLevel
        );

    float3 F =
        ie_pbr_fresnel_schlick(
            F0,
            HdotV
        );

    float specularValue =
        min(
            D * G,
            max(
                directSpecularLimit,
                IE_PBR_EPSILON
            )
        );

    float3 diffuse =
        ie_pbr_prepare_diffuse_albedo(albedo) *
        (1.0f - metallic) *
        IE_PBR_INV_PI;

    // diffuse*(1-F) + specular*F, each with the shared cosine term.
    diffuseLobe =
        diffuse *
        (1.0f - F) *
        NdotL;

    specularLobe =
        float3(
            specularValue,
            specularValue,
            specularValue
        ) *
        F *
        NdotL;

    // This is a broad specular return, not a metallic diffuse leak.  F0 keeps
    // the reflected colour authored by the conductor Albedo; roughness
    // controls how much energy escapes the unresolved single GGX direction;
    // localLight guarantees that only real dynamic local-light radiance can
    // feed it.  The shared NdotL still preserves surface orientation.
    float conductorEnergyCoverage =
        saturate(
            materialRoughness *
            IE_PBR_CONDUCTOR_REFERENCE_ROUGHNESS_GAIN
        ) *
        metallic *
        localLightWeight;

    float3 presentedF0 =
        ie_pbr_prepare_diffuse_albedo(F0);

    float conductorEnergyStrength =
        IE_PBR_LOCAL_CONDUCTOR_ENERGY_STRENGTH;

    specularLobe +=
        presentedF0 *
        conductorEnergyCoverage *
        conductorEnergyStrength *
        IE_PBR_INV_PI *
        NdotL;
}

#endif
