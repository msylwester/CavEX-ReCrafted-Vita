/* Copyright (c) 2026 CavEX: ReCrafted Vita port contributors.
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* resources/vertex.shader and fragment.shader in Cg, the language of the
 * Vita's shader compiler. Keep them in step with the GLSL files. Differences:
 *  - on/off uniforms are floats (gfx.c sets them with glUniform1i, and vitaGL
 *    converts the value to the uniform's own type);
 *  - a matrix that GL uploads column by column arrives here as rows, so a
 *    vector goes on the left of mul();
 *  - the 256 entry light table is not uploaded. The shader works out Beta's
 *    brightness of a level itself (WorldProvider.generateLightBrightnessTable),
 *    from the skylight subtraction and the brightness of level 0. With an
 *    indexed array of the 16 levels, level 15 came out darker than 14 on a real
 *    console (not in Vita3K), so sunlit ground was darker than walls;
 *  - the holiday leaf-light mask is left out. Its location lookup returns -1
 *    and the calls that set it do nothing. */
#ifndef CAVEX_VITA_SHADERS_H
#define CAVEX_VITA_SHADERS_H

static const char vita_vertex_shader[] =
	"uniform float4x4 mv;\n"
	"uniform float4x4 proj;\n"
	"uniform float4x4 texm;\n"
	"uniform float enable_lighting;\n"
	"uniform float sky_subtract;\n"
	"uniform float light_floor;\n"
	"uniform float fog_density;\n"
	"void main(\n"
	"	float3 a_pos,\n"
	"	float4 a_color,\n"
	"	float2 a_texcoord,\n"
	"	float2 a_light,\n"
	"	out float4 v_position : POSITION,\n"
	"	out float2 v_texcoord : TEXCOORD0,\n"
	"	out float4 v_color : TEXCOORD1,\n"
	"	out float3 v_pos : TEXCOORD2)\n"
	"{\n"
	"	if(enable_lighting > 0.5f) {\n"
	"		float level = clamp(max(a_light.y, a_light.x - sky_subtract), 0.0f, 15.0f) / 15.0f;\n"
	"		float bright = level / (4.0f - 3.0f * level) * (1.0f - light_floor) + light_floor;\n"
	"		v_color = float4(bright * a_color.rgb, 1.0f);\n"
	"	} else {\n"
	"		v_color = a_color;\n"
	"	}\n"
	"	v_pos = fog_density > 0.0f ? mul(float4(a_pos, 1.0f), mv).xyz * fog_density : a_pos;\n"
	"	v_texcoord = mul(float4(a_texcoord, 0.0f, 1.0f), texm).xy;\n"
	"	v_position = mul(mul(float4(a_pos, 1.0f), mv), proj);\n"
	"}\n";

static const char vita_fragment_shader[] =
	"uniform sampler2D tex;\n"
	"uniform float enable_texture;\n"
	"uniform float enable_alpha;\n"
	"uniform float alpha_ref;\n"
	"uniform float enable_fog;\n"
	"uniform float2 fog_delta;\n"
	"uniform float fog_distance;\n"
	"uniform float fog_density;\n"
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
	"	if(enable_fog > 0.5f && fog_density > 0.0f)\n"
	"		fog = 1.0f - exp(-length(v_pos));\n"
	"	else if(enable_fog > 0.5f)\n"
	"		fog = saturate((length(fog_delta + v_pos.xz) - fog_distance * 0.25f)\n"
	"			/ (fog_distance * 0.75f));\n"
	"	frag.rgb *= tint_modulate;\n"
	"	frag.rgb = lerp(frag.rgb, tint_color, tint_amount);\n"
	"	return float4(lerp(frag.rgb, fog_color, fog), frag.a);\n"
	"}\n";

/* The same picture for chunks alone, which fill most of the screen: always lit
 * and textured, never tinted as a whole. "#define FOG" (or "#define LIQUID_FOG", for
 * a camera in water or lava) and "#define CUTOUT" go in front as needed. Without discard the GPU skips what is hidden behind nearer
 * blocks. The fog's distance goes from vertex to pixel already scaled. */
static const char vita_chunk_vertex_shader[] =
	"uniform float4x4 mv;\n"
	"uniform float4x4 proj;\n"
	"uniform float4x4 texm;\n"
	"uniform float sky_subtract;\n"
	"uniform float light_floor;\n"
	"uniform float3 fog;\n"
	"uniform float fog_density;\n"
	"void main(\n"
	"	float3 a_pos,\n"
	"	float4 a_color,\n"
	"	float2 a_texcoord,\n"
	"	float2 a_light,\n"
	"	out float4 v_position : POSITION,\n"
	"	out float2 v_texcoord : TEXCOORD0,\n"
	"	out float3 v_color : TEXCOORD1\n"
	"#ifdef FOG\n"
	"	, out float2 v_fog : TEXCOORD2\n"
	"#endif\n"
	"#ifdef LIQUID_FOG\n"
	"	, out float3 v_fog : TEXCOORD2\n"
	"#endif\n"
	"	)\n"
	"{\n"
	"	float level = clamp(max(a_light.y, a_light.x - sky_subtract), 0.0f, 15.0f) / 15.0f;\n"
	"	float bright = level / (4.0f - 3.0f * level) * (1.0f - light_floor) + light_floor;\n"
	"	v_color = bright * a_color.rgb;\n"
	"	v_texcoord = mul(float4(a_texcoord, 0.0f, 1.0f), texm).xy;\n"
	"#ifdef FOG\n"
	"	v_fog = (a_pos.xz + fog.xy) * fog.z;\n"
	"#endif\n"
	"#ifdef LIQUID_FOG\n"
	"	v_fog = mul(float4(a_pos, 1.0f), mv).xyz * fog_density;\n"
	"#endif\n"
	"	v_position = mul(mul(float4(a_pos, 1.0f), mv), proj);\n"
	"}\n";

static const char vita_chunk_fragment_shader[] =
	"uniform sampler2D tex;\n"
	"#ifdef CUTOUT\n"
	"uniform float alpha_ref;\n"
	"#endif\n"
	"uniform float3 fog_color;\n"
	"half4 main(\n"
	"	float2 v_texcoord : TEXCOORD0,\n"
	"	float3 v_color : TEXCOORD1\n"
	"#ifdef FOG\n"
	"	, float2 v_fog : TEXCOORD2\n"
	"#endif\n"
	"#ifdef LIQUID_FOG\n"
	"	, float3 v_fog : TEXCOORD2\n"
	"#endif\n"
	"	) : COLOR\n"
	"{\n"
	"	half4 frag = tex2D(tex, v_texcoord);\n"
	"#ifdef CUTOUT\n"
	"	if(frag.a < alpha_ref)\n"
	"		discard;\n"
	"#endif\n"
	"	frag.rgb *= (half3)v_color;\n"
	"#ifdef FOG\n"
	"	half fog = saturate(length(v_fog) - 1.0f / 3.0f);\n"
	"	frag.rgb = lerp(frag.rgb, (half3)fog_color, fog);\n"
	"#endif\n"
	"#ifdef LIQUID_FOG\n"
	"	half fog = 1.0f - exp(-length(v_fog));\n"
	"	frag.rgb = lerp(frag.rgb, (half3)fog_color, fog);\n"
	"#endif\n"
	"	return frag;\n"
	"}\n";

#endif
