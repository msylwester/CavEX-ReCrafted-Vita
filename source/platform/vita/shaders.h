/* Copyright (c) 2026 CavEX: ReCrafted Vita port contributors.
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* resources/vertex.shader and fragment.shader in Cg, the language of the
 * Vita's shader compiler. Keep them in step with the GLSL files. Differences:
 *  - on/off uniforms are floats (gfx.c sets them with glUniform1i, and vitaGL
 *    converts the value to the uniform's own type);
 *  - a matrix that GL uploads column by column arrives here as rows, so a
 *    vector goes on the left of mul();
 *  - the 256 entry light table is not uploaded. The shader does the lookup of
 *    gfx_build_lightmap itself, from the 16 brightness levels and the skylight
 *    subtraction, which keeps the uniforms copied for each draw small;
 *  - vitaGL writes the elements of a float array 8 bytes apart, but the
 *    compiler packs them, so glUniform1fv on a float[n] overran the uniform
 *    buffer on the heap. The levels are a float4 each; the fallback shader has
 *    a float array of twice the length and reads every second element;
 *  - the holiday leaf-light mask is left out. Its location lookup returns -1
 *    and the calls that set it do nothing. */
#ifndef CAVEX_VITA_SHADERS_H
#define CAVEX_VITA_SHADERS_H

#define VITA_VERTEX_SHADER(levels, level) \
	"uniform float4x4 mv;\n" \
	"uniform float4x4 proj;\n" \
	"uniform float4x4 texm;\n" \
	"uniform float enable_lighting;\n" \
	"uniform float sky_subtract;\n" \
	"uniform " levels ";\n" \
	"void main(\n" \
	"	float3 a_pos,\n" \
	"	float4 a_color,\n" \
	"	float2 a_texcoord,\n" \
	"	float2 a_light,\n" \
	"	out float4 v_position : POSITION,\n" \
	"	out float2 v_texcoord : TEXCOORD0,\n" \
	"	out float4 v_color : TEXCOORD1,\n" \
	"	out float3 v_pos : TEXCOORD2)\n" \
	"{\n" \
	"	if(enable_lighting > 0.5f) {\n" \
	"		int index = int(max(a_light.y, a_light.x - sky_subtract) + 0.5f);\n" \
	"		v_color = float4(" level " * a_color.rgb, 1.0f);\n" \
	"	} else {\n" \
	"		v_color = a_color;\n" \
	"	}\n" \
	"	v_pos = a_pos;\n" \
	"	v_texcoord = mul(float4(a_texcoord, 0.0f, 1.0f), texm).xy;\n" \
	"	v_position = mul(mul(float4(a_pos, 1.0f), mv), proj);\n" \
	"}\n"

static const char vita_vertex_shader[]
	= VITA_VERTEX_SHADER("float4 lighting[16]", "lighting[index].x");
static const char vita_vertex_shader_fallback[]
	= VITA_VERTEX_SHADER("float lighting[32]", "lighting[index * 2]");

static const char vita_fragment_shader[] =
	"uniform sampler2D tex;\n"
	"uniform float enable_texture;\n"
	"uniform float enable_alpha;\n"
	"uniform float alpha_ref;\n"
	"uniform float enable_fog;\n"
	"uniform float2 fog_delta;\n"
	"uniform float fog_distance;\n"
	"uniform float3 fog_color;\n"
	"uniform float3 tint_color;\n"
	"uniform float tint_amount;\n"
	"uniform float3 tint_modulate;\n"
	"float4 main(\n"
	"	float2 v_texcoord : TEXCOORD0,\n"
	"	float4 v_color : TEXCOORD1,\n"
	"	float3 v_pos : TEXCOORD2) : COLOR\n"
	"{\n"
	"	float4 frag = v_color;\n"
	"	if(enable_texture > 0.5f)\n"
	"		frag *= tex2D(tex, v_texcoord);\n"
	"	if(enable_alpha > 0.5f && frag.a < alpha_ref)\n"
	"		discard;\n"
	"	float fog = 0.0f;\n"
	"	if(enable_fog > 0.5f)\n"
	"		fog = saturate((length(fog_delta + v_pos.xz) - fog_distance * 0.25f)\n"
	"			/ (fog_distance * 0.75f));\n"
	"	frag.rgb *= tint_modulate;\n"
	"	frag.rgb = lerp(frag.rgb, tint_color, tint_amount);\n"
	"	return float4(lerp(frag.rgb, fog_color, fog), frag.a);\n"
	"}\n";

#endif
