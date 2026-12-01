// Wet ground: a quad over the screen (CRenderTarget::phase_wetmask). The light on ground that faces up is the
// same everywhere, so it is worked out here.
#include "common.h"

uniform float4	screen_res;		// x: width, y: height, zw: one over them

struct vf
{
	float2	tc		: TEXCOORD0;
	float4	c0		: COLOR0;
	float4	hpos	: SV_Position;
};

vf main (float4 P : POSITIONT, float2 tc : TEXCOORD0, float4 color : COLOR0)
{
	vf		o;

	P.xy		+= 0.5f;
	o.hpos.x	= P.x * screen_res.z * 2 - 1;
	o.hpos.y	= (P.y * screen_res.w * 2 - 1) * -1;
	o.hpos.zw	= P.zw;
	o.tc		= tc;

	float3	N		= float3 (0, 1, 0);
	float3	L_final	= 0.5f * v_hemi (N) + 0.5f * v_sun (N) + L_ambient.rgb;
	o.c0		= float4 (L_final, 1);
	return o;
}
