-- Rain puddles (level.puddles): the level water look on quads the renderer builds itself (phase_puddles).

function normal(shader, t_base, t_second, t_detail)
	shader	:begin		("water_puddles", "water_puddles")
			:sorting	(2, false)
			:blend		(true, blend.srcalpha, blend.invsrcalpha)
			:zb			(true, false)
			:distort	(true)
			:fog		(true)

	shader:dx10texture	("s_base",		"water\\water_water")
	shader:dx10texture	("s_nmap",		"water\\water_normal")
	shader:dx10texture	("s_env0",		"$user$sky0")
	shader:dx10texture	("s_env1",		"$user$sky1")
	shader:dx10texture	("s_position",	"$user$position")
	shader:dx10texture	("s_image",		"$user$puddles_image")
	shader:dx10texture	("s_wetmask",	"$user$wetmask")

	shader:dx10sampler	("smp_base")
	shader:dx10sampler	("smp_nofilter")
	shader:dx10sampler	("smp_rtlinear")
end
