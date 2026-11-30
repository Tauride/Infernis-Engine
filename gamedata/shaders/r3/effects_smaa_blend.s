-- SMAA anti-aliasing, pass 3 of 3 (CRenderTarget::phase_smaa): the frame with its edges blended.

function normal(shader, t_base, t_second, t_detail)
	shader	:begin		("smaa_blend", "smaa_blend")
			:sorting	(2, false)
			:blend		(false, blend.one, blend.zero)
			:zb			(false, false)
			:fog		(false)

	shader:dx10texture	("s_image",		"$user$generic0")
	shader:dx10texture	("s_blendtex",	"$user$smaa_weights")

	shader:dx10sampler	("smp_nofilter")
	shader:dx10sampler	("smp_rtlinear")
end
