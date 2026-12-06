// gfx_xenos_tgr.cpp — the TGR renderer interface (brally
// ports/tgrally/platform/render/rdr.h) on the Xbox 360's Xenos GPU through xsdk.
//
// ESQUELETO v0. Origin: the Xenos plumbing of dkr360's gfx_xenos.cpp (the
// Star Fox / Smash / Zelda ports' backend, reshaped by Matherzin for Golden
// Balloon) — GPU open, 720p present with 3 front buffers, texture pool,
// vertex ring, UI drawing. What changed: the frontend is NOT Golden
// Balloon's fast3d/GfxRenderingAPI. The TGR's rcp.c already did the RSP/RDP
// work and hands over RDR triangles/rects (rdr.h), so this file implements
// rdr_* directly. Do NOT copy dkr360's 256-variant fast3d.frag scheme: the
// RDR combiner (RDR_CC_*, 2 cycles, LOD, fog) is a different combiner — the
// shader here (xenos/rcp.frag) evaluates it from uniforms, in the shape of
// brally's rdr_gl.c U-block.
//
// What works in v0: display open (or headless on Xenia), texture upload,
// frame begin/end + present, triangles drawn with the standard shader.
// What does NOT work yet (TODO, logged, never a crash):
//   - the combiner mapping: only cycle 1 is evaluated; cycle 2, LOD,
//     fog_blend and alpha_compare fall back and log once per new combiner.
//   - rdr_rect: drawn as two triangles through the same path (fill/copy
//     modes need their own path — see TODO in RdrRect).
//   - orientation: the vertex shader flips Y (N64 clip space is Y-up);
//     confirm on the first Xenia capture.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

extern "C" {
#include <xsdk/gpu.h>
#include <xsdk/kernel.h>
#include <xsdk/log.h>
#include <xsdk/present.h>
#include <xsdk/shader.h>
#include <xsdk/texture.h>

#include "rdr.h" // via include dir: brally ports/tgrally/platform/render
}

#include "tgr360_shaders.h"
#include "tgr360_prof.h"

extern "C" void Tgr360_LogMemory(const char *where);
extern "C" void tgr360_menu_render(void); // tgr360_menu.cpp (stub in v0)

namespace {

// One 720p target in eDRAM, resolved into a front buffer at the end of each
// frame; one vertex shader, one pixel shader (rcp.frag) fed by uniforms.
constexpr uint32_t kPoolBytes = 16u << 20;
constexpr uint32_t kTextureAlign = 4096;
constexpr uint32_t kFramesInFlight = 2;
constexpr uint32_t kVertexRingBytes = 8u << 20;

struct XenosTexture {
	XsdkTexture texture = {};
	volatile uint32_t *memory = nullptr;
	uint32_t bytes = 0;
	uint16_t width = 0;
	uint16_t height = 0;
	bool linear = false;
	uint32_t addressU = 0;
	uint32_t addressV = 0;
	XsdkSamplerState sampler = {};
	bool samplerDirty = true;
	int samplerFilter = -1; // RDR filter the sampler was built for (0 point, 1 bilinear)
};

struct UiVertex {
	float x, y;
	float u, v;
	uint32_t color;
};
static_assert(sizeof(UiVertex) == 20, "UiVertex");

struct TgrVtx {
	float x, y, z, w; // clip space, as RdrVtx gives it
	float s, t;
	float r, g, b, a;
};

struct X {
	bool open = false;
	bool headless = false;
	uint32_t width = 1280, height = 720;
	// Letterboxed 4:3 viewport inside the 720p frame (the N64 picture).
	uint32_t vpX = 160, vpY = 0, vpW = 960, vpH = 720;
	uint32_t fbW = 320, fbH = 240;
	float fps = 0.0f;
	bool gpuHung = false;
	// Loaded shaders (XsdkShader), NOT the built containers: a built
	// shader (XsdkBuiltShader, tgr360_shaders.h) is only the container;
	// xsdk_shader_load turns it into a shader the GPU can run, and
	// xsdk_shader_set_vertex_layout patches its fetches for TgrVtx.
	// (An earlier version kept XsdkBuiltShader here and passed it to
	// xsdk_gpu_set_shaders, which takes const XsdkShader*: a compile
	// error. DKR loads its shaders this way in XenosInit.)
	XsdkShader vertex = {};
	XsdkShader pixel = {};
	XsdkShader uiVertex = {};
	XsdkShader uiPixel = {};
	XsdkBlendState blendOff = {};
	XsdkBlendState blendAlpha = {};
	XsdkBlendState blendAdd = {};
	XsdkBlendState colorNone = {};
	int lastBlend = -1; // RDR_BLEND_* as last set, -1 none (set_target resets it)
	XsdkTexture whiteTexture = {};
	std::map<int, XenosTexture> textures;
	int nextTexture = 1;
	uint8_t *pool = nullptr;
	uint32_t poolUsed = 0;
	uint8_t *vertexRing = nullptr;
	uint32_t vertexRingUsed = 0;
	RdrState cur = {};
	uint64_t unmappedCombiners = 0;
};

static X s_x;

// --- pools ----------------------------------------------------------------------
static void *PoolAlloc(uint32_t bytes, uint32_t align)
{
	uint32_t off = (s_x.poolUsed + align - 1) & ~(align - 1);
	if (off + bytes > kPoolBytes)
		return nullptr;
	void *p = s_x.pool + off;
	s_x.poolUsed = off + bytes;
	return p;
}

static void *VertexSpace(uint32_t bytes, uint32_t *addr)
{
	uint32_t off = (s_x.vertexRingUsed + 255) & ~255u;
	if (off + bytes > kVertexRingBytes)
		return nullptr;
	*addr = (uint32_t)(uintptr_t)(s_x.vertexRing + off);
	s_x.vertexRingUsed = off + bytes;
	return s_x.vertexRing + off;
}

// --- textures -------------------------------------------------------------------
// DKR's CreateTextureStorage shape: xsdk_texture_init works out the layout
// (tiled: size_bytes is bigger than w*h*4, the tiles pad to 32x32) and
// xsdk_texture_attach puts the texels at GPU memory. The earlier version
// left t.texture zeroed (a TODO) and uploaded into it anyway, so every
// textured draw read the white texture.
static void ApplySampler(XenosTexture &t, int filter)
{
	XsdkSampler s = {};
	s.mag_filter = filter != 0 ? XSDK_FILTER_LINEAR : XSDK_FILTER_POINT;
	s.min_filter = s.mag_filter;
	s.mip_filter = XSDK_FILTER_POINT;
	s.address_u = t.addressU;
	s.address_v = t.addressV;
	xsdk_texture_sampler_state(&t.sampler, &s);
	t.samplerFilter = filter;
	t.samplerDirty = false;
}

static bool AllocTextureStorage(XenosTexture &t, uint32_t w, uint32_t h)
{
	XsdkTexture tex = {};
	if (!NT_SUCCESS(xsdk_texture_init(&tex, XSDK_FORMAT_R8G8B8A8, w, h, 1, true)))
		return false;
	void *mem = PoolAlloc(tex.size_bytes, kTextureAlign);
	if (!mem)
		return false;
	xsdk_texture_attach(&tex, (volatile uint32_t *)mem);
	t.texture = tex;
	t.memory = (volatile uint32_t *)mem;
	t.bytes = tex.size_bytes;
	t.width = (uint16_t)w;
	t.height = (uint16_t)h;
	t.samplerDirty = true;
	t.samplerFilter = -1;
	return true;
}

static int UploadTexture(const uint8_t *rgba, int w, int h)
{
	if (!rgba || w <= 0 || h <= 0)
		return 0;
	int id = s_x.nextTexture++;
	XenosTexture &t = s_x.textures[id];
	if (!AllocTextureStorage(t, (uint32_t)w, (uint32_t)h)) {
		s_x.textures.erase(id);
		return 0;
	}
	xsdk_texture_upload(&t.texture, 0, rgba, (uint32_t)w * 4);
	xsdk_gpu_invalidate(t.texture.address, t.bytes);
	t.linear = true;
	t.addressU = t.addressV = XSDK_ADDRESS_CLAMP;
	ApplySampler(t, 1); // bilinear until a draw asks for point
	return id;
}

// --- combiner -------------------------------------------------------------------
// v0: the shader evaluates cycle 1 from uniforms. Anything beyond that
// (cycle 2, LOD, fog_blend, alpha_compare) is logged once per new combiner
// and drawn with the cycle-1 result. See GAP_ANALYSIS.md §3.
static bool CombinerIsMapped(const RdrState *st)
{
	if (st->cycle != 1)
		return false;
	if (st->lod_levels != 0 || st->fog_blend || st->alpha_compare != 0)
		return false;
	return true;
}

static void NoteCombiner(const RdrState *st)
{
	if (CombinerIsMapped(st))
		return;
	// One log line per distinct unmapped combiner would spam; count them.
	s_x.unmappedCombiners++;
	if (s_x.unmappedCombiners == 1 || s_x.unmappedCombiners % 600 == 0)
		xsdk_log_write("tgr360: combiner nao mapeado (cycle %d lod %d fog %d acmp %d) — "
			       "desenhando com o ciclo 1, contagem %llu",
			       st->cycle, st->lod_levels, st->fog_blend, st->alpha_compare,
			       (unsigned long long)s_x.unmappedCombiners);
}

// Push the draw's RDP state to the shader. Layout mirrors brally's rdr_gl U
// block (cc[4][4], prim, env, fog, tiles) so the shader can stay the same
// shape as the GL one. TilePush semantics (defined here, not in rdr.h):
//   org  = {s0, t0, sscale, tscale} (texels, and the tile's shift as a scale)
//   size = {w, h, 0, 0}             (decoded image size, texels)
//   wrap = {mirror_s, mirror_t, mask_s, mask_t}
//   cl   = {clamp_s, clamp_t, clamp_w, clamp_h}
struct RcpPush {
	int32_t cc[4][4];
	float prim[4], env[4], fog[4], blendc[4];
	float plod, scale;
	float k4, k5, pad0, pad1;
	int32_t cycle, filter, fog_blend, alpha_cmp, ntex, balpha, lodn, seed;
	float fb[2];
	struct TilePush {
		float org[4];
		int32_t size[4], wrap[4], cl[4];
	} tile[2];
};
static_assert(sizeof(RcpPush) == 320, "RcpPush must match rcp.frag's Push block");

static void PushState(const RdrState *st)
{
	RcpPush push = {};
	for (int c = 0; c < 2; c++) {
		for (int i = 0; i < 4; i++) {
			push.cc[c][i] = st->cc.rgb[c][i];
			push.cc[c + 2][i] = st->cc.a[c][i];
		}
	}
	memcpy(push.prim, st->prim, sizeof push.prim);
	memcpy(push.env, st->env, sizeof push.env);
	memcpy(push.fog, st->fog, sizeof push.fog);
	memcpy(push.blendc, st->blend, sizeof push.blendc);
	push.cycle = st->cycle;
	push.filter = st->filter;
	push.fog_blend = st->fog_blend;
	push.alpha_cmp = st->alpha_compare;
	push.plod = st->prim_lod_frac;
	push.scale = s_x.fbW ? (float)s_x.vpW / (float)s_x.fbW : 1.0f;
	push.k4 = st->k4;
	push.k5 = st->k5;
	push.ntex = (st->tile[0].tex != 0) + (st->tile[1].tex != 0);
	push.fb[0] = (float)s_x.fbW;
	push.fb[1] = (float)s_x.fbH;
	for (int i = 0; i < 2; i++) {
		const RdrTile &t = st->tile[i];
		push.tile[i].org[0] = t.s0;
		push.tile[i].org[1] = t.t0;
		push.tile[i].org[2] = t.sscale;
		push.tile[i].org[3] = t.tscale;
		push.tile[i].size[0] = t.w;
		push.tile[i].size[1] = t.h;
		push.tile[i].wrap[0] = t.mirror_s;
		push.tile[i].wrap[1] = t.mirror_t;
		push.tile[i].wrap[2] = t.mask_s;
		push.tile[i].wrap[3] = t.mask_t;
		push.tile[i].cl[0] = t.clamp_s;
		push.tile[i].cl[1] = t.clamp_t;
		push.tile[i].cl[2] = t.clamp_w;
		push.tile[i].cl[3] = t.clamp_h;
	}
	xsdk_gpu_set_vertex_constants(0, (const float *)&push, sizeof(push) / 16);
	// The pixel shader is the one that reads the combiner: the same
	// block has to be set on the pixel constants too, at the register
	// the shader compiler put it (build_shaders.py's RCP_FRAG_PUSH —
	// the earlier version only set the vertex constants, so the pixel
	// shader read zeros). The vertex shader declares the block but
	// never reads it, so its constants at register 0 are harmless.
	// RcpPush is 320 bytes = 20 float-constant registers.
	static_assert(RCP_FRAG_PUSH_REGISTERS == 20, "RcpPush must be 20 registers");
	xsdk_gpu_set_pixel_constants(RCP_FRAG_PUSH, (const float *)&push, RCP_FRAG_PUSH_REGISTERS);
}

static void SetBlend(const RdrState *st)
{
	// RDR_BLEND_OPAQUE/ALPHA/ADD/MEM -> the DKR backend's blend states.
	// xsdk_gpu_set_target turns blending off, so set it on every draw;
	// the cache only skips a repeat of the same mode within a frame.
	int mode = st->blend_mode;
	if (mode == s_x.lastBlend)
		return;
	s_x.lastBlend = mode;
	switch (mode) {
	case RDR_BLEND_ALPHA:
		xsdk_gpu_set_blend(&s_x.blendAlpha);
		break;
	case RDR_BLEND_ADD:
		xsdk_gpu_set_blend(&s_x.blendAdd);
		break;
	case RDR_BLEND_MEM:
		xsdk_gpu_set_blend(&s_x.colorNone);
		break;
	case RDR_BLEND_OPAQUE:
	default:
		xsdk_gpu_set_blend(&s_x.blendOff);
		break;
	}
}

static void DrawTrianglesInternal(const RdrState *st, const RdrVtx *v, int n)
{
	if (n < 3 || s_x.gpuHung)
		return;
	NoteCombiner(st);
	PushState(st);
	SetBlend(st);
	xsdk_gpu_set_scissor((uint32_t)st->scissor[0], (uint32_t)st->scissor[1],
			      (uint32_t)(st->scissor[2] - st->scissor[0]),
			      (uint32_t)(st->scissor[3] - st->scissor[1]));
	uint32_t vbytes = (uint32_t)n * (uint32_t)sizeof(TgrVtx);
	uint32_t vaddr = 0;
	void *vmem = VertexSpace(vbytes, &vaddr);
	if (!vmem)
		return;
	memcpy(vmem, v, vbytes);
	xsdk_gpu_invalidate(vaddr, vbytes);
	// Non-indexed draws are not in the DKR backend's vocabulary; build the
	// trivial index buffer (0, 1, 2, ...) in the same ring and draw indexed.
	uint32_t ibytes = ((uint32_t)n * 2 + 3) & ~3u;
	uint32_t iaddr = 0;
	void *imem = VertexSpace(ibytes, &iaddr);
	if (!imem)
		return;
	uint16_t *idx = (uint16_t *)imem;
	for (int i = 0; i < n; i++)
		idx[i] = (uint16_t)i;
	xsdk_gpu_invalidate(iaddr, ibytes);
	if (st->tile[0].tex != 0) {
		auto it = s_x.textures.find(st->tile[0].tex);
		if (it != s_x.textures.end()) {
			if (it->second.samplerFilter != st->filter)
				ApplySampler(it->second, st->filter);
			xsdk_gpu_set_texture(RCP_FRAG_SAMPLER_0_0, &it->second.texture, &it->second.sampler);
		}
	}
	if (st->tile[1].tex != 0) {
		auto it = s_x.textures.find(st->tile[1].tex);
		if (it != s_x.textures.end()) {
			if (it->second.samplerFilter != st->filter)
				ApplySampler(it->second, st->filter);
			xsdk_gpu_set_texture(RCP_FRAG_SAMPLER_0_1, &it->second.texture, &it->second.sampler);
		}
	}
	xsdk_gpu_set_shaders(&s_x.vertex, &s_x.pixel);
	// The generated header says to set a shader's literals after each
	// xsdk_gpu_set_shaders; PushState (above) already set the push
	// constants, the literals are the shaders' own compile-time values.
	xsdk_built_shader_set_literals(&rcp_vert);
	xsdk_built_shader_set_literals(&rcp_frag);
	xsdk_gpu_set_vertices(0, vaddr, vbytes);
	xsdk_gpu_draw_indexed(XSDK_PRIMITIVE_TRIANGLE_LIST, iaddr, (uint32_t)n, false);
}

} // namespace

extern "C" {

// --- the display (host_xsdk.c calls these) ---------------------------------------
int tgr360_video_init(int *width, int *height)
{
	NTSTATUS s = xsdk_gpu_open();
	if (!NT_SUCCESS(s)) {
		xsdk_log_write("xenos: xsdk_gpu_open failed: 0x%08X", (unsigned)s);
		return -1;
	}
	uint32_t w = 1280, h = 720;
	s = xsdk_present_open(XSDK_DISPLAY_720P, 3, 1, &w, &h);
	if (!NT_SUCCESS(s)) {
		xsdk_log_write("xenos: xsdk_present_open failed: 0x%08X; going on without a display (Xenia?)",
			       (unsigned)s);
		s_x.headless = true;
		w = 1280;
		h = 720;
	} else {
		s_x.open = true;
	}
	s_x.width = w;
	s_x.height = h;
	// 4:3 letterbox inside 720p.
	s_x.vpW = h * 4 / 3;
	s_x.vpX = (w - s_x.vpW) / 2;
	s_x.vpY = 0;
	s_x.vpH = h;
	*width = (int)w;
	*height = (int)h;
	xsdk_log_write("xenos: display %ux%u viewport %ux%u+%u+%u", (unsigned)w, (unsigned)h,
		       (unsigned)s_x.vpW, (unsigned)s_x.vpH, (unsigned)s_x.vpX, (unsigned)s_x.vpY);
	return 0;
}

void tgr360_video_size(int *w, int *h)
{
	*w = (int)s_x.width;
	*h = (int)s_x.height;
}

int tgr360_video_headless(void)
{
	return s_x.headless ? 1 : 0;
}

float tgr360_video_fps(void)
{
	return s_x.fps;
}

void tgr360_video_present(void)
{
	/* The frame went to the front buffer in rdr_frame_end already. */
}

// --- rdr.h ------------------------------------------------------------------------
int rdr_init(void)
{
	// The display is open by now (host_window_open runs before the
	// first graphics task, which is what calls rdr_init). In --headless
	// the window never opens and there is no GPU to load shaders on:
	// decline, and the game runs on without drawing, as rdr_null does.
	if (!s_x.open && !s_x.headless)
		return 0;
	// GPU memory for the pools when the GPU is open (DKR's pools and
	// vertex rings are xsdk_gpu_alloc; malloc is only the fallback).
	s_x.pool = (uint8_t *)xsdk_gpu_alloc(kPoolBytes);
	s_x.vertexRing = (uint8_t *)xsdk_gpu_alloc(kVertexRingBytes);
	if (!s_x.pool)
		s_x.pool = (uint8_t *)malloc(kPoolBytes);
	if (!s_x.vertexRing)
		s_x.vertexRing = (uint8_t *)malloc(kVertexRingBytes);
	if (!s_x.pool || !s_x.vertexRing)
		return 0;
	// Shaders: load the built containers and patch the vertex shaders'
	// fetches for the vertex layouts (DKR's XenosInit shape). TgrVtx is
	// pos float4 @0, st float2 @16, rgba float4 @24 (stride 40);
	// UiVertex is pos float2 @0, uv float2 @8, colour ubyte4 @16.
	NTSTATUS s = xsdk_shader_load(&s_x.vertex, rcp_vert.container, rcp_vert.container_bytes);
	if (NT_SUCCESS(s)) {
		const uint32_t stride = sizeof(TgrVtx);
		static const XsdkVertexElement layout[] = {
			{ .usage = XSDK_USAGE_POSITION, .usage_index = 0, .format = XSDK_VERTEX_FLOAT4, .stream = 0, .offset_bytes = 0 },
			{ .usage = XSDK_USAGE_TEXCOORD, .usage_index = 0, .format = XSDK_VERTEX_FLOAT2, .stream = 0, .offset_bytes = 16 },
			{ .usage = XSDK_USAGE_COLOR, .usage_index = 0, .format = XSDK_VERTEX_FLOAT4, .stream = 0, .offset_bytes = 24 },
		};
		s = xsdk_shader_set_vertex_layout(&s_x.vertex, layout, 3, &stride);
	}
	if (NT_SUCCESS(s))
		s = xsdk_shader_load(&s_x.pixel, rcp_frag.container, rcp_frag.container_bytes);
	if (NT_SUCCESS(s))
		s = xsdk_shader_load(&s_x.uiVertex, ui_vert.container, ui_vert.container_bytes);
	if (NT_SUCCESS(s)) {
		const uint32_t stride = sizeof(UiVertex);
		static const XsdkVertexElement layout[] = {
			{ .usage = XSDK_USAGE_POSITION, .usage_index = 0, .format = XSDK_VERTEX_FLOAT2, .stream = 0, .offset_bytes = 0 },
			{ .usage = XSDK_USAGE_TEXCOORD, .usage_index = 0, .format = XSDK_VERTEX_FLOAT2, .stream = 0, .offset_bytes = 8 },
			{ .usage = XSDK_USAGE_COLOR, .usage_index = 0, .format = XSDK_VERTEX_UBYTE4N, .stream = 0, .offset_bytes = 16 },
		};
		s = xsdk_shader_set_vertex_layout(&s_x.uiVertex, layout, 3, &stride);
	}
	if (NT_SUCCESS(s))
		s = xsdk_shader_load(&s_x.uiPixel, ui_frag.container, ui_frag.container_bytes);
	if (!NT_SUCCESS(s)) {
		xsdk_log_write("tgr360: loading shaders failed: 0x%08X", (unsigned)s);
		return 0;
	}
	// Blend states (DKR's XenosInit shape).
	const XsdkBlend off = { XSDK_BLEND_ONE, XSDK_BLEND_ZERO, XSDK_BLEND_OP_ADD, XSDK_BLEND_ONE, XSDK_BLEND_ZERO,
				XSDK_BLEND_OP_ADD, XSDK_WRITE_ALL, false };
	const XsdkBlend alpha = { XSDK_BLEND_SRC_ALPHA, XSDK_BLEND_ONE_MINUS_SRC_ALPHA, XSDK_BLEND_OP_ADD,
				  XSDK_BLEND_SRC_ALPHA, XSDK_BLEND_ONE_MINUS_SRC_ALPHA, XSDK_BLEND_OP_ADD,
				  XSDK_WRITE_ALL, false };
	const XsdkBlend add = { XSDK_BLEND_SRC_ALPHA, XSDK_BLEND_ONE, XSDK_BLEND_OP_ADD,
				XSDK_BLEND_SRC_ALPHA, XSDK_BLEND_ONE, XSDK_BLEND_OP_ADD,
				XSDK_WRITE_ALL, false };
	XsdkBlend none = off;
	none.write_mask = 0;
	xsdk_gpu_blend_state(&s_x.blendOff, &off);
	xsdk_gpu_blend_state(&s_x.blendAlpha, &alpha);
	xsdk_gpu_blend_state(&s_x.blendAdd, &add);
	xsdk_gpu_blend_state(&s_x.colorNone, &none);
	xsdk_log_write("tgr360: rdr_xenos init (combiner ciclo 1 apenas)");
	return 1;
}

void rdr_window(void)
{
	/* The host's window is the Xenos display, already open. */
}

int rdr_presents(void)
{
	return 1; /* frames reach the display by themselves (rdr_frame_end) */
}

void rdr_frame_begin(float fb_w, float fb_h)
{
	s_x.fbW = (uint32_t)fb_w;
	s_x.fbH = (uint32_t)fb_h;
	s_x.vertexRingUsed = 0;
	if (s_x.open || s_x.headless) {
		// The eDRAM target for this frame (DKR's XenosStartFrame);
		// set_target also turns blending off, so SetBlend re-applies
		// the mode on the first draw (lastBlend reset).
		xsdk_gpu_set_target(s_x.width, s_x.height);
		s_x.lastBlend = -1;
	}
	xsdk_gpu_set_viewport((float)s_x.vpX - 0.5f, (float)s_x.vpY - 0.5f, (float)s_x.vpW,
			      (float)s_x.vpH, 0.0f, 1.0f);
	xsdk_gpu_set_scissor(s_x.vpX, s_x.vpY, s_x.vpW, s_x.vpH);
}

int rdr_texture(const uint8_t *rgba, int w, int h)
{
	unsigned long long t0 = tgr360_tb();
	int id = UploadTexture(rgba, w, h);
	tgr360_prof_add(TGR360_PROF_TEXTURE, tgr360_tb() - t0);
	return id;
}

void rdr_texture_free(int tex)
{
	s_x.textures.erase(tex);
}

void rdr_triangles(const RdrState *st, const RdrVtx *v, int n)
{
	unsigned long long t0 = tgr360_tb();
	DrawTrianglesInternal(st, v, n);
	tgr360_prof_add(TGR360_PROF_FLUSH, tgr360_tb() - t0);
}

void rdr_rect(const RdrState *st, float x0, float y0, float x1, float y1, float s, float t, float dsdx,
	      float dtdy, int fill, const float rgba[4])
{
	// TODO: fill mode (fill != 0: solid colour, no texture) and copy mode
	// (fill == 2) need their own path — v0 draws every rect as two
	// triangles through the triangle path, which is wrong for fills.
	(void)dsdx;
	(void)dtdy;
	RdrVtx v[6];
	float w = 1.0f;
	// Framebuffer pixels -> clip space (-1..1 of the viewport).
	float cx0 = x0 / s_x.fbW * 2.0f - 1.0f, cx1 = x1 / s_x.fbW * 2.0f - 1.0f;
	float cy0 = 1.0f - y0 / s_x.fbH * 2.0f, cy1 = 1.0f - y1 / s_x.fbH * 2.0f;
	float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;
	if (fill != 0 && rgba) {
		r = rgba[0];
		g = rgba[1];
		b = rgba[2];
		a = rgba[3];
	}
	RdrVtx quad[4] = {
		{ cx0, cy0, 0.0f, w, s, t, r, g, b, a },
		{ cx1, cy0, 0.0f, w, s + (x1 - x0) * dsdx, t, r, g, b, a },
		{ cx1, cy1, 0.0f, w, s + (x1 - x0) * dsdx, t + (y1 - y0) * dtdy, r, g, b, a },
		{ cx0, cy1, 0.0f, w, s, t + (y1 - y0) * dtdy, r, g, b, a },
	};
	v[0] = quad[0];
	v[1] = quad[1];
	v[2] = quad[2];
	v[3] = quad[0];
	v[4] = quad[2];
	v[5] = quad[3];
	DrawTrianglesInternal(st, v, 6);
}

void rdr_clear_depth(void)
{
	/* TODO: clear the Xenos depth buffer. */
}

int rdr_covers(void)
{
	return 0; /* the RCP layer adds its own coverage fill */
}

void rdr_vi(uint32_t ctrl)
{
	/* TODO: the VI's control register (gamma, dither, AA mode) — apply
	 * gamma when the VI asks for it, like rdr_gl does on the blit. */
	(void)ctrl;
}

void rdr_frame_end(void)
{
	unsigned long long t0 = tgr360_tb();
	if (!s_x.gpuHung) {
		tgr360_menu_render(); // stub in v0
		// Resolve the eDRAM target into a front buffer and present it
		// (DKR's XenosEndFrame). Headless (Xenia without a display):
		// the picture goes nowhere.
		if (s_x.open && !s_x.headless) {
			uint32_t address = 0;
			if (NT_SUCCESS(xsdk_present_begin(&address, 5000))) {
				xsdk_gpu_resolve(address, s_x.width, s_x.height, 0xFF000000);
				xsdk_present_end();
			} else {
				xsdk_log_write("tgr360: no front buffer came free");
				xsdk_gpu_resolve(xsdk_present_buffer_address(0), s_x.width, s_x.height, 0xFF000000);
			}
		}
		// The vertex ring is a single ring, reused from frame_begin:
		// wait for this frame's GPU work before the next frame
		// overwrites it (DKR keeps two rings and waits on the older
		// fence; one ring and a wait each frame is the simple
		// correct shape). A timeout means the GPU is hung: stop
		// drawing rather than stalling two seconds every frame.
		if (!NT_SUCCESS(xsdk_gpu_wait(xsdk_gpu_fence(), 2000))) {
			xsdk_log_write("tgr360: a espera pela GPU estourou o tempo");
			s_x.gpuHung = true;
		}
	}
	tgr360_prof_add(TGR360_PROF_ENDFRAME, tgr360_tb() - t0);
	tgr360_prof_frame();
}

const uint32_t *rdr_frame_pixels(int *w, int *h)
{
	*w = 0;
	*h = 0;
	return nullptr; /* the renderer presents itself; no readback in v0 */
}

} // extern "C"
