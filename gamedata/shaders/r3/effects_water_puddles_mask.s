-- Wet ground (level.wetmask): a full-screen pass over the frame (CRenderTarget::phase_wetmask).

function normal(shader, t_base, t_second, t_detail)
	shader	:begin		("water_puddles_mask", "water_puddles_mask")
			:sorting	(2, false)
			:blend		(true, blend.srcalpha, blend.invsrcalpha)
			:zb			(false, false)
			:fog		(false)

	shader:dx10texture	("s_nmap",		"water\\water_normal")
	shader:dx10texture	("s_env0",		"$user$sky0")
	shader:dx10texture	("s_env1",		"$user$sky1")
	shader:dx10texture	("s_position",	"$user$position")
	shader:dx10texture	("s_normal",	"$user$normal")
	shader:dx10texture	("s_diffuse",	"$user$albedo")
	shader:dx10texture	("s_image",		"$user$puddles_image")
	shader:dx10texture	("s_wetmask",	"$user$wetmask")
	shader:dx10texture	("s_wetmask_height", "$user$wetmask_height")

	shader:dx10sampler	("smp_base")
	shader:dx10sampler	("smp_nofilter")
	shader:dx10sampler	("smp_rtlinear")
end
