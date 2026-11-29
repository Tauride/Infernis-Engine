// Rain puddles: level quads in world space (CRenderTarget::phase_puddles).
#include "common.h"
#include "shared\waterconfig.h"
#include "shared\watermove.h"

struct vf
{
	float2	tbase	: TEXCOORD0;
	float2	tnorm0	: TEXCOORD1;
	float2	tnorm1	: TEXCOORD2;
	float3	v2point	: TEXCOORD3;
	float4	c0		: COLOR0;
	float	fog		: FOG;
	float4	hpos	: SV_Position;
};

vf main (float4 P : POSITION, float4 color : COLOR0)
{
	vf		o;

	o.v2point	= P.xyz - eye_position;
	o.tbase		= P.xz * 0.3f;
	o.tnorm0	= watermove_tc (o.tbase * W_DISTORT_BASE_TILE_0, P.xz, W_DISTORT_AMP_0);
	o.tnorm1	= watermove_tc (o.tbase * W_DISTORT_BASE_TILE_1, P.xz, W_DISTORT_AMP_1);

	// No lightmap here: sky and sun light on a surface that faces up.
	float3	N		= float3 (0, 1, 0);
	float3	L_final	= 0.5f * v_hemi (N) + 0.5f * v_sun (N) + L_ambient.rgb;

	o.hpos		= mul (m_VP, P);
	o.fog		= saturate (calc_fogging (P));
	o.c0		= float4 (L_final, 1);
	return o;
}
