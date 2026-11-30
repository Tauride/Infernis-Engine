-- SMAA anti-aliasing, pass 2 of 3 (CRenderTarget::phase_smaa): the blending weights of the edge pixels.

function normal(shader, t_base, t_second, t_detail)
	shader	:begin		("smaa_weight", "smaa_weight")
			:sorting	(2, false)
			:blend		(false, blend.one, blend.zero)
			:zb			(false, false)
			:fog		(false)

	shader:dx10texture	("s_edgetex",	"$user$smaa_edges")
	shader:dx10texture	("s_areatex",	"shaders\\smaa\\smaa_area_tex_dx10")
	shader:dx10texture	("s_searchtex",	"shaders\\smaa\\smaa_search_tex")

	shader:dx10sampler	("smp_nofilter")
	shader:dx10sampler	("smp_rtlinear")
end
