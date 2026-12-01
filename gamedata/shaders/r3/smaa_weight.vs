// SMAA, pass 2 of 3: how much each edge pixel blends with its neighbours. A quad over the screen.
#include "common.h"

uniform float4	screen_res;		// x: width, y: height, zw: one over them

#define SMAA_HLSL_4
#define SMAA_RT_METRICS	screen_res.zwxy
#define SMAA_PRESET_HIGH
#define SMAA_INCLUDE_VS 1
#define SMAA_INCLUDE_PS 0
#include "smaa.h"

struct vf
{
	float2	tc			: TEXCOORD0;
	float2	pixcoord	: TEXCOORD1;
	float4	offset[3]	: TEXCOORD2;
	float4	hpos		: SV_Position;
};

vf main (float4 P : POSITIONT, float2 tc : TEXCOORD0, float4 color : COLOR0)
{
	vf		o;
	P.xy		+= 0.5f;
	o.hpos.x	= P.x * screen_res.z * 2 - 1;
	o.hpos.y	= (P.y * screen_res.w * 2 - 1) * -1;
	o.hpos.zw	= P.zw;
	o.tc		= tc;
	SMAABlendingWeightCalculationVS (tc, o.pixcoord, o.offset);
	return o;
}
