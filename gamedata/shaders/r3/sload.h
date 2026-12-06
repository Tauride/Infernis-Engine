#ifndef SLOAD_H
#define SLOAD_H

#include "common.h"

#ifdef	MSAA_ALPHATEST_DX10_1
#if MSAA_SAMPLES == 2
static const float2 MSAAOffsets[2] = { float2(4,4), float2(-4,-4) };
#endif
#if MSAA_SAMPLES == 4
static const float2 MSAAOffsets[4] = { float2(-2,-6), float2(6,-2), float2(-6,2), float2(2,6) };
#endif
#if MSAA_SAMPLES == 8
static const float2 MSAAOffsets[8] = { float2(1,-3), float2(-1,3), float2(5,1), float2(-3,-5),
											   float2(-5,5), float2(-7,-1), float2(3,7), float2(7,-7) };
#endif
#endif	//	MSAA_ALPHATEST_DX10_1

//////////////////////////////////////////////////////////////////////////////////////////
// Bumped surface loader                //
//////////////////////////////////////////////////////////////////////////////////////////
struct surface_bumped
{
	float4 base;
	float3 normal;

	// Legacy X-Ray value
	float gloss;

	// Height / virtual height
	float height;

	// PBR data
	float metallic;
	float roughness;
	float ao;
	float pbr_reserved;

	// Dielectric reflectance, 0.5 = 4%. Layout 1 has no such map.
	float specular;
};

#ifdef IE_MATERIAL_V2
// A version 2 material ([material] in the sidecar LTX, uber_deffer.cpp):
//   s_mat_normal   R normal X, G normal Y, Z rebuilt   (IE_MATERIAL_NORMAL)
//   s_mat_surface  R AO, G roughness, B metallic, A specular level   (IE_MATERIAL_SURFACE)
// and two constants per material. A map that is not there reads as a flat
// normal or as white, so the constants alone are the values then.
Texture2D s_mat_normal;
Texture2D s_mat_surface;
uniform float4 ie_material_tint;   // rgb base colour tint, a normal strength
uniform float4 ie_material_scales; // roughness, metallic, specular, AO strength

surface_bumped sload_material(float2 tc)
{
	surface_bumped S;

	S.base = s_base.Sample(smp_base, tc);
	S.base.rgb *= ie_material_tint.rgb;

#ifdef IE_MATERIAL_NORMAL
	float2 normalXY = s_mat_normal.Sample(smp_base, tc).xy * 2.0f - 1.0f;
	float normalZ = sqrt(saturate(1.0f - dot(normalXY, normalXY)));

	S.normal = normalize(float3(normalXY * ie_material_tint.a, max(normalZ, 0.001f)));
#else
	S.normal = float3(0.0f, 0.0f, 1.0f);
#endif

#ifdef IE_MATERIAL_SURFACE
	float4 surface = s_mat_surface.Sample(smp_base, tc);
#else
	float4 surface = float4(1.0f, 1.0f, 1.0f, 1.0f);
#endif

	S.ao = lerp(1.0f, surface.r, ie_material_scales.w);
	S.roughness = saturate(surface.g * ie_material_scales.x);
	S.metallic = saturate(surface.b * ie_material_scales.y);
	S.specular = saturate(surface.a * ie_material_scales.z);

	S.gloss = 1.0f - S.roughness;
	S.height = 0.0f;
	S.pbr_reserved = 0.0f;

	return S;
}
#endif // IE_MATERIAL_V2

#if defined(USE_PBR) && defined(IE_MATERIAL_A_TARGET)
// What a PBR surface writes to the material target of the G-buffer.
float4 sload_material_a(surface_bumped S)
{
	return gbuf_pack_material_a(S.metallic, S.ao, S.specular, IE_SHADING_MODEL_DEFAULT, 0u);
}
#endif

float4 tbase(float2 tc)
{
	return	s_base.Sample(smp_base, tc);
}

float sample_height(float2 tc)
{
#ifdef USE_PBR
	// PBR:
	// _bump.R = Height
	return s_bump.Sample(smp_base, tc).r;
#else
	// Legacy X-Ray:
	// _bump#.A = Height
	return s_bumpX.Sample(smp_base, tc).a;
#endif
}

float sample_height_lod0(float2 tc)
{
#ifdef USE_PBR
	return s_bump.SampleLevel(smp_base, tc, 0).r;
#else
	return s_bumpX.SampleLevel(smp_base, tc, 0).a;
#endif
}

#if defined(ALLOW_STEEPPARALLAX) && defined(USE_STEEPPARALLAX)

static const float fParallaxStartFade = 8.0f;
static const float fParallaxStopFade = 12.0f;

void UpdateTC(inout p_bumped I)
{
	if (I.position.z < fParallaxStopFade)
	{
		const float maxSamples = 25;
		const float minSamples = 5;
		const float fParallaxOffset = -0.013;

		float3	 eye = mul(float3x3(I.M1.x, I.M2.x, I.M3.x,
			I.M1.y, I.M2.y, I.M3.y,
			I.M1.z, I.M2.z, I.M3.z), -I.position.xyz);

		eye = normalize(eye);

		//	Calculate number of steps
		float nNumSteps = lerp(maxSamples, minSamples, eye.z);

		float	fStepSize = 1.0 / nNumSteps;
		float2	vDelta = eye.xy * fParallaxOffset * 1.2;
		float2	vTexOffsetPerStep = fStepSize * vDelta;

		//	Prepare start data for cycle
		float2	vTexCurrentOffset = I.tcdh;
		float	fCurrHeight = 0.0;
		float	fCurrentBound = 1.0;

		for (int i = 0; i < nNumSteps; ++i)
		{
			if (fCurrHeight < fCurrentBound)
			{
				vTexCurrentOffset += vTexOffsetPerStep;
				fCurrHeight = sample_height_lod0(vTexCurrentOffset.xy);
				fCurrentBound -= fStepSize;
			}
		}

		/*
				[unroll(25)]	//	Doesn't work with [loop]
				for( ;fCurrHeight < fCurrentBound; fCurrentBound -= fStepSize )
				{
					vTexCurrentOffset += vTexOffsetPerStep;
					fCurrHeight = s_bumpX.SampleLevel( smp_base, vTexCurrentOffset.xy, 0 ).a;
				}
		*/
		//	Reconstruct previouse step's data
		vTexCurrentOffset -= vTexOffsetPerStep;
		float fPrevHeight = sample_height(vTexCurrentOffset.xy);

		//	Smooth tc position between current and previouse step
		float	fDelta2 = ((fCurrentBound + fStepSize) - fPrevHeight);
		float	fDelta1 = (fCurrentBound - fCurrHeight);
		float	fParallaxAmount = (fCurrentBound * fDelta2 - (fCurrentBound + fStepSize) * fDelta1) / (fDelta2 - fDelta1);
		float	fParallaxFade = smoothstep(fParallaxStopFade, fParallaxStartFade, I.position.z);
		float2	vParallaxOffset = vDelta * ((1 - fParallaxAmount) * fParallaxFade);
		float2	vTexCoord = I.tcdh + vParallaxOffset;

		//	Output the result
		I.tcdh = vTexCoord;

#if defined(USE_TDETAIL) && defined(USE_STEEPPARALLAX)
		I.tcdbump = vTexCoord * dt_params;
#endif
	}

}

#elif	defined(USE_PARALLAX) || defined(USE_STEEPPARALLAX)

void UpdateTC(inout p_bumped I)
{
	float3	 eye = mul(float3x3(I.M1.x, I.M2.x, I.M3.x,
		I.M1.y, I.M2.y, I.M3.y,
		I.M1.z, I.M2.z, I.M3.z), -I.position.xyz);

	float height = sample_height(I.tcdh);
	height = height * (parallax.x) + (parallax.y);	//
	float2	new_tc = I.tcdh + height * normalize(eye);	//

	//	Output the result
	I.tcdh = new_tc;
}

#else	//	USE_PARALLAX

void UpdateTC(inout p_bumped I)
{
	;
}

#endif	//	USE_PARALLAX

void decode_bump(
	float4 Nu,
	float4 NuE,
	inout surface_bumped S
)
{
#ifdef USE_PBR

	// ------------------------------------------------
	// PBR texture layout
	//
	// _bump:
	// R = Height
	// G/B/A = Normal
	//
	// _bump#:
	// R = Metallic
	// G = Roughness
	// B = Reserved
	// A = AO
	// ------------------------------------------------

	// Existing X-Ray packing:
	// A = Normal X
	// B = Normal Y
	//
	// Reconstruct Z so _bump# is no longer needed
	// for normal correction.
	float2 normalXY = Nu.wz * 2.0f - 1.0f;

	S.normal.xy = normalXY;
	S.normal.z = sqrt(
		saturate(
			1.0f - dot(normalXY, normalXY)
		)
	);

	S.metallic = saturate(NuE.r);
	S.roughness = saturate(NuE.g);
	S.pbr_reserved = NuE.b;
	S.ao = saturate(NuE.a);
	S.specular = 0.5f;

	// Temporary bridge for old lighting.
	// Later gloss disappears from the PBR lighting path.
	S.gloss = 1.0f - S.roughness;

	// Actual PBR height map.
	S.height = Nu.r;

#else

	// Original X-Ray path — untouched
	S.normal = Nu.wzy + (NuE.xyz - 1.0h);
	S.gloss = Nu.x * Nu.x;
	S.height = NuE.z;

	S.metallic = 0.0f;
	S.roughness = 1.0f - S.gloss;
	S.ao = 1.0f;
	S.pbr_reserved = 0.0f;
	S.specular = 0.5f;

#endif
}

surface_bumped sload_i(p_bumped I)
{
	surface_bumped	S;

	UpdateTC(I);	//	All kinds of parallax are applied here.

	float4 Nu =
		s_bump.Sample(smp_base, I.tcdh);

	float4 NuE =
		s_bumpX.Sample(smp_base, I.tcdh);

	S.base = tbase(I.tcdh);

	decode_bump(Nu, NuE, S);
	//S.height	= 0;

#ifdef USE_TDETAIL

	float4 detail = s_detail.Sample(smp_base, I.tcdbump);
	S.base.rgb = S.base.rgb * detail.rgb * 2;

#ifdef USE_TDETAIL_BUMP

	float4 NDetail =
		s_detailBump.Sample(smp_base, I.tcdbump);

	float4 NDetailX =
		s_detailBumpX.Sample(smp_base, I.tcdbump);

	S.gloss =
		S.gloss * NDetail.x * 2;

	S.normal +=
		NDetail.wzy +
		NDetailX.xyz -
		1.0h;

#else

	S.gloss =
		S.gloss * detail.w * 2;

#endif

#endif // USE_TDETAIL

	return S;
}

surface_bumped sload_i(p_bumped I, float2 pixeloffset)
{
	surface_bumped	S;

	// apply offset
#ifdef	MSAA_ALPHATEST_DX10_1
	I.tcdh.xy += pixeloffset.x * ddx(I.tcdh.xy) + pixeloffset.y * ddy(I.tcdh.xy);
#endif

	UpdateTC(I);	//	All kinds of parallax are applied here.

	float4 	Nu = s_bump.Sample(smp_base, I.tcdh);		// IN:	normal.gloss
	float4 	NuE = s_bumpX.Sample(smp_base, I.tcdh);	// IN:	normal_error.height

	S.base = tbase(I.tcdh);				//	IN:  rgb.a
	decode_bump(Nu, NuE, S);
	//S.height	= 0;

#ifdef        USE_TDETAIL
#ifdef        USE_TDETAIL_BUMP
#ifdef MSAA_ALPHATEST_DX10_1
#if ( (!defined(ALLOW_STEEPPARALLAX) ) && defined(USE_STEEPPARALLAX) )
	I.tcdbump.xy += pixeloffset.x * ddx(I.tcdbump.xy) + pixeloffset.y * ddy(I.tcdbump.xy);
#endif
#endif

	float4 NDetail = s_detailBump.Sample(smp_base, I.tcdbump);
	float4 NDetailX = s_detailBumpX.Sample(smp_base, I.tcdbump);
	S.gloss = S.gloss * NDetail.x * 2;
	//S.normal			+= NDetail.wzy-.5;
	S.normal += NDetail.wzy + NDetailX.xyz - 1.0h; //	(Nu.wzyx - .5h) + (E-.5)

	float4 detail = s_detail.Sample(smp_base, I.tcdbump);
	S.base.rgb = S.base.rgb * detail.rgb * 2;

	//	S.base.rgb			= float3(1,0,0);
#else        //	USE_TDETAIL_BUMP
#ifdef MSAA_ALPHATEST_DX10_1
	I.tcdbump.xy += pixeloffset.x * ddx(I.tcdbump.xy) + pixeloffset.y * ddy(I.tcdbump.xy);
#endif
	float4 detail = s_detail.Sample(smp_base, I.tcdbump);
	S.base.rgb = S.base.rgb * detail.rgb * 2;
	S.gloss = S.gloss * detail.w * 2;
#endif        //	USE_TDETAIL_BUMP
#endif

	return S;
}


surface_bumped sload(p_bumped I)
{
#ifdef IE_MATERIAL_V2
	return sload_material(I.tcdh);
#else
	surface_bumped      S = sload_i(I);
#ifndef USE_PBR
	S.normal.z *= 0.5;
#endif

#ifdef	GBUFFER_OPTIMIZATION
	S.height = 0;
#endif	//	GBUFFER_OPTIMIZATION
	return              S;
#endif	//	IE_MATERIAL_V2
}

surface_bumped sload(p_bumped I, float2 pixeloffset)
{
#ifdef IE_MATERIAL_V2
	float2 tc = I.tcdh.xy;
#ifdef	MSAA_ALPHATEST_DX10_1
	tc += pixeloffset.x * ddx(I.tcdh.xy) + pixeloffset.y * ddy(I.tcdh.xy);
#endif
	return sload_material(tc);
#else
	surface_bumped      S = sload_i(I, pixeloffset);
#ifndef USE_PBR
	S.normal.z *= 0.5;
#endif
#ifdef	GBUFFER_OPTIMIZATION
	S.height = 0;
#endif	//	GBUFFER_OPTIMIZATION
	return              S;
#endif	//	IE_MATERIAL_V2
}

#endif
