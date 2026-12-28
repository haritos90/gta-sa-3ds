#ifndef GTASA_3DS_CTRU_ABI_H
#define GTASA_3DS_CTRU_ABI_H

#include <stddef.h>
#include <stdint.h>
#include <3ds.h>
#include <citro3d.h>

// Plain-POD DVLE register summary safe across libctru short-enum and port 32-bit-enum views.
typedef struct {
    u32 mainOffset;
    u32 outmapMask;
    u32 outmapData[8];
    u32 outmapMode;
    u32 outmapClock;
} PortDirectShaderDesc;

// libctru structs, read with libctru's enum sizes
// - port code builds with 32-bit enums
// - DVLE_s holds enums, so its size differs
#ifdef __cplusplus
extern "C" {
#endif

DVLE_s *PortShaderEntry(DVLB_s *dvlb, unsigned index);
// Extract vertex shader DVLE register fields across libctru's short-enum ABI boundary.
bool PortCtruGetDirectShaderDesc(const shaderProgram_s *prog, PortDirectShaderDesc *out);
// Create right-eye render target sharing depth buffer across the short-enum ABI boundary.
C3D_RenderTarget *PortRenderTargetCreateSharedDepth(C3D_RenderTarget *primary);
// Create offscreen render target backed by a VRAM texture across the short-enum ABI.
C3D_RenderTarget *PortRenderTargetCreateFromTex(C3D_Tex *tex, int depth16);
// Apply ARM11 clock speedup and L2 cache via libctru and return PTM results.
void PortCtruConfigureCpuClock(int oldMode, int *outNew3dsKnown, int *outIsNew3ds, int32_t *outPtmInitResult,
                               int32_t *outPtmConfigResult);
// Time a deterministic ARM11 ALU loop in 268.11 MHz system ticks.
uint64_t PortCtruProbeCpuTicks(uint32_t iterations, uint32_t *outCycles);

#ifdef __cplusplus
}
#endif

// Struct layout checks evaluated under both short-enum (libctru) and 32-bit-enum (port) compilation views:
// - bit-field placement parity is verified separately by compiling and comparing ctru_abi_probe_3ds.c
#ifdef __cplusplus
#define PORT_ABI_CHECK(name, cond) typedef char port_abi_check_##name[(cond) ? 1 : -1]
#else
#define PORT_ABI_CHECK(name, cond) _Static_assert(cond, #name)
#endif

#if __ARM_SIZEOF_MINIMAL_ENUM == 1
#define PORT_ABI_VIEW(lib, port) (lib)
#else
#define PORT_ABI_VIEW(lib, port) (port)
#endif

// each view must really use its enum size
PORT_ABI_CHECK(enum_view, sizeof(GPU_TEXCOLOR) == PORT_ABI_VIEW(1, 4));
PORT_ABI_CHECK(enum_view_wide, sizeof(GPU_Primitive_t) == PORT_ABI_VIEW(2, 4));

// enums passed by pointer keep one size
PORT_ABI_CHECK(resource_limit_type, sizeof(ResourceLimitType) == 4);
PORT_ABI_CHECK(mem_perm, sizeof(MemPerm) == 4);
PORT_ABI_CHECK(mem_op, sizeof(MemOp) == 4);

// layouts that match under both enum sizes
PORT_ABI_CHECK(tex_size, sizeof(C3D_Tex) == 24);
PORT_ABI_CHECK(tex_data, offsetof(C3D_Tex, data) == 0);
PORT_ABI_CHECK(tex_height, offsetof(C3D_Tex, height) == 8);
PORT_ABI_CHECK(tex_width, offsetof(C3D_Tex, width) == 10);
PORT_ABI_CHECK(tex_param, offsetof(C3D_Tex, param) == 12);
PORT_ABI_CHECK(tex_border, offsetof(C3D_Tex, border) == 16);
PORT_ABI_CHECK(tex_max_level, offsetof(C3D_Tex, maxLevel) == 22);
PORT_ABI_CHECK(tex_init_size, sizeof(C3D_TexInitParams) == 8);
PORT_ABI_CHECK(tex_init_width, offsetof(C3D_TexInitParams, width) == 0);
PORT_ABI_CHECK(tex_init_height, offsetof(C3D_TexInitParams, height) == 2);
PORT_ABI_CHECK(tex_env_size, sizeof(C3D_TexEnv) == 20);
PORT_ABI_CHECK(dvlb_size, sizeof(DVLB_s) == 24);
PORT_ABI_CHECK(dvlb_num, offsetof(DVLB_s, numDVLE) == 0);
PORT_ABI_CHECK(dvlb_entries, offsetof(DVLB_s, DVLE) == 20);
PORT_ABI_CHECK(program_size, sizeof(shaderProgram_s) == 20);
PORT_ABI_CHECK(program_vertex, offsetof(shaderProgram_s, vertexShader) == 0);
PORT_ABI_CHECK(shader_instance_size, sizeof(shaderInstance_s) == 32);
PORT_ABI_CHECK(direct_shader_desc_size, sizeof(PortDirectShaderDesc) == 48);

// layouts that differ, never dereferenced by port code
PORT_ABI_CHECK(dvle_size, sizeof(DVLE_s) == PORT_ABI_VIEW(92, 100));
PORT_ABI_CHECK(frame_buf_size, sizeof(C3D_FrameBuf) == PORT_ABI_VIEW(16, 24));
PORT_ABI_CHECK(target_size, sizeof(C3D_RenderTarget) == PORT_ABI_VIEW(36, 48));
// C3D_RenderTargetClear takes &target->frameBuf inline
PORT_ABI_CHECK(target_frame_buf, offsetof(C3D_RenderTarget, frameBuf) == 8);

#endif
