-- SMAA anti-aliasing, pass 1 of 3 (CRenderTarget::phase_smaa): the edges of the finished frame.

function normal(shader, t_base, t_second, t_detail)
	shader	:begin		("smaa_edge", "smaa_edge")
			:sorting	(2, false)
			:blend		(false, blend.one, blend.zero)
			:zb			(false, false)
			:fog		(false)

	shader:dx10texture	("s_image",		"$user$generic0")

	shader:dx10sampler	("smp_nofilter")
	shader:dx10sampler	("smp_rtlinear")
end
