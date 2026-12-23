/*
# TyraX PC target - the ps2sdk calls the engine makes, answered on a PC
# (docs/pc-target.md). Generated once from the ps2sdk headers' prototypes,
# then edited by hand. Everything the PC does differently happens above this
# layer (platform/pc.hpp hooks); these only keep PS2-only code paths that
# still run on PC - VRAM setup, packet building, module loading - harmless.
# Licensed under Apache License 2.0
*/

#include <cstdlib>
#include <cstring>
#include <tamtypes.h>
#include <kernel.h>
#include <dma.h>
#include <draw.h>
#include <graph.h>
#include <packet2.h>
#include <libpad.h>
#include <audsrv.h>
#include <sifrpc.h>
#include <sifcmd.h>
#include <loadfile.h>
#include <iopcontrol.h>
#include <sbv_patches.h>
#include <libkbd.h>
#include <libmouse.h>
#include <libsd.h>
#include <ee_debug.h>
#include <timer.h>
#include "platform/cycles.hpp"

// GCC's unused-parameter noise is the point of a stub file.
#pragma GCC diagnostic ignored "-Wunused-parameter"

// ps2sdk's v2.0.0 takes these plain, later ones const: whichever it is here.
template <class F> struct StartOf;
template <class R, class Q, class C, class P, class L> struct StartOf<R (*)(Q, C, P, L)> {
  using Prim = P;
  using Color = L;
};
using PrimStart = StartOf<decltype(&draw_prim_start)>;

extern "C" {

void FlushCache(s32 operation) {}
void SyncDCache(void *start, void *end) {}
void InvalidDCache(void *start, void *end) {}
s32 AddIntcHandler(s32 cause, s32 (*handler_func)(s32 cause), s32 next) { return 0; }
s32 RemoveIntcHandler(s32 cause, s32 handler_id) { return 0; }
int EnableIntc(int intc) { return 0; }
int DisableIntc(int intc) { return 0; }
int EIntr(void) { return 0; }
int DIntr(void) { return 0; }
void *GetExceptionHandler(int except_no) { return nullptr; }
void SetVCommonHandler(s32 handler_num, void *handler_func) {}
void SetVTLBRefillHandler(s32 handler_num, void *handler_func) {}
u64 GetTimerSystemTime(void) { return (u64)Tyra::Platform::cycles(); }
void *EndOfHeap(void) { return nullptr; }
// mod_res is the module's own start result, which the IRX loader asserts on:
// it must be written, or the caller reads an uninitialised int.
int SifExecModuleBuffer(void *ptr, u32 size, u32 arg_len, const char *args, int *mod_res) {
  if (mod_res) *mod_res = 0;
  return 0;
}
int SifIopReset(const char *arg, int mode) { return 1; }
// Modules the game asks the IOP for (the memory card's MCMAN/MCSERV): there is
// no IOP, and pc_memcard.cpp needs none, so every load "succeeds".
int SifLoadModule(const char *path, int arg_len, const char *args) { return 0; }
// ps2_screenshot (the devkit's VRAM readback) is in pc_platform.cpp: it reads
// the last shown frame out of OpenGL.
int SifIopSync(void) { return 1; }
void sceSifInitRpc(int mode) {}
void sceSifAddCmdHandler(int cid, SifCmdHandler_t handler, void *harg) {}
int sceSifDmaStat(int trid) { return 0; }
int sceSifSetDma(SifDmaTransfer_t *dmat, int count) { return 0; }
void dma_channel_fast_waits(int channel) {}
int dma_channel_initialize(int channel, void *handler, int flags) { return 0; }
void dma_channel_send_packet2(packet2_t *packet2, int channel, u8 flush_cache) {}
int dma_channel_wait(int channel, int timeout) { return 0; }
qword_t *draw_clear(qword_t *q, int context, float x, float y, float width, float height, int r, int g, int b) { return q; }
void draw_disable_blending() {}
qword_t *draw_disable_tests(qword_t *q, int context, zbuffer_t *z) { return q; }
void draw_enable_blending() {}
qword_t *draw_enable_tests(qword_t *q, int context, zbuffer_t *z) { return q; }
qword_t *draw_finish(qword_t *q) { return q; }
qword_t *draw_framebuffer(qword_t *q, int context, framebuffer_t *frame) { return q; }
unsigned char draw_log2(unsigned int x) { unsigned char r = 0; while (x > 1) { x >>= 1; r++; } return r; }
qword_t *draw_prim_end(qword_t *q,int nreg, u64 reglist) { return q; }
qword_t *draw_prim_start(qword_t *q, int context, PrimStart::Prim prim, PrimStart::Color color) { return q; }
qword_t *draw_primitive_xyoffset(qword_t *q, int context, float x, float y) { return q; }
qword_t *draw_rect_textured(qword_t *q, int context, texrect_t *rect) { return q; }
qword_t *draw_setup_environment(qword_t *q, int context, framebuffer_t *frame, zbuffer_t *z) { return q; }
qword_t *draw_texture_flush(qword_t *q) { return q; }
qword_t *draw_texture_transfer(qword_t *q, void *src, int width, int height, int psm, int dest, int dest_width) { return q; }
qword_t *draw_texture_wrapping(qword_t *q, int context, texwrap_t *wrap) { return q; }
void draw_wait_finish(void) {}
int ee_dbg_install(int levels) { return 0; }
EE_ExceptionHandler *ee_dbg_set_level1_handler(int cause, EE_ExceptionHandler *handler) { return nullptr; }
void graph_enable_output(void) {}
int graph_get_region(void) { return GRAPH_MODE_NTSC; }
void graph_set_bgcolor(unsigned char r, unsigned char g, unsigned char b) {}
void graph_set_framebuffer(int context, int fbp, int width, int psm, int x, int y) {}
void graph_set_framebuffer_filtered(int fbp, int width, int psm, int x, int y) {}
int graph_set_mode(int interlace, int mode, int ffmd, int flicker_filter) { return 0; }
int graph_set_screen(int x, int y, int width, int height) { return 0; }
void graph_wait_vsync(void) {}
int sbv_patch_disable_prefix_check(void) { return 0; }
int sbv_patch_enable_lmb(void) { return 0; }
int sbv_patch_fileio(void) { return 0; }
u32 sceSdGetAddr(u16 entry) { return 0; }
u16 sceSdGetParam(u16 entry) { return 0; }
// sceSdGetSwitch is in pc_audio.cpp: it knows which voices are free.
int sceSdInit(int flag) { return 0; }
void sceSdSetCoreAttr(u16 entry, u16 value) {}
int sceSdSetEffectAttr(int core, const sceSdEffectAttr *attr) { return 0; }
void sceSdSetParam(u16 entry, u16 value) {}
void sceSdSetSwitch(u16 entry, u32 value) {}
int PS2KbdInit(void) { return 0; }
int PS2KbdReadRaw(PS2KbdRawKey *key) { return 0; }
int PS2KbdSetReadmode(u32 readMode) { return 0; }
int PS2MouseInit(void) { return 0; }
int PS2MouseRead(PS2MouseData *) { return 0; }
int PS2MouseSetReadMode(u32 readMode) { return 0; }

// packet2: plain memory, so the engine can keep building packets that are
// then dropped instead of sent to a DMA channel.
packet2_t* packet2_create(u16 qwords, enum Packet2Type type,
                          enum Packet2Mode mode, u8 tte) {
  auto* p = static_cast<packet2_t*>(std::calloc(1, sizeof(packet2_t)));
  p->max_qwords_count = qwords;
  p->type = type;
  p->mode = mode;
  p->tte = tte;
  p->base = static_cast<qword_t*>(std::aligned_alloc(64, ((size_t)qwords * 16 + 63) / 64 * 64));
  std::memset(p->base, 0, (size_t)qwords * 16);
  p->next = p->base;
  return p;
}
void packet2_free(packet2_t* p) {
  if (!p) return;
  std::free(p->base);
  std::free(p);
}
void packet2_reset(packet2_t* p, u8 clear_mem) {
  p->next = p->base;
  p->tag_opened_at = nullptr;
  p->vif_code_opened_at = nullptr;
  if (clear_mem) std::memset(p->base, 0, (size_t)p->max_qwords_count * 16);
}
void packet2_vif_add_micro_program(packet2_t*, u32, u32*, u32*) {}
u32 packet2_vif_close_unpack_auto(packet2_t* p, u32, u32) {
  p->vif_code_opened_at = nullptr;
  return 0;
}

// The ps2sdk link script's symbols and the exception vector.
void __ee_level1_ex_vector() {}
}  // extern "C"

u8 _ftext, _etext;
void* _gp;

// IOP modules: the PC loads none.
#define TYRA_PC_NO_IRX(name) \
  u8 name##_irx[1];          \
  int size_##name##_irx = 0;
TYRA_PC_NO_IRX(sio2man)
TYRA_PC_NO_IRX(padman)
TYRA_PC_NO_IRX(libsd)
TYRA_PC_NO_IRX(audsrv)
TYRA_PC_NO_IRX(ps2snd)
TYRA_PC_NO_IRX(iomanX)
TYRA_PC_NO_IRX(fileXio)
TYRA_PC_NO_IRX(usbd)
TYRA_PC_NO_IRX(usbmass_bd)
TYRA_PC_NO_IRX(bdm)
TYRA_PC_NO_IRX(bdmfs_fatfs)
TYRA_PC_NO_IRX(ps2kbd)
TYRA_PC_NO_IRX(ps2mouse)

// VU microprograms: the PC draws with OpenGL, so each is an empty range.
#if defined(NXDK)
// The Xbox's (MSVC-style) C++ ABI spells a variable's type into its symbol,
// so there the stand-ins match the engine's own declarations exactly:
// scalars, and the one C array (stapip_vu1_program.cpp).
#define TYRA_PC_NO_VU(name) u32 name##_CodeStart, name##_CodeEnd;
extern "C" {
u32 StaPipQuantizedDecode_CodeStart[1], StaPipQuantizedDecode_CodeEnd[1];
u32 StaPipVU1SkinDecode_CodeStart[1], StaPipVU1SkinDecode_CodeEnd[1];  // TyraX: VU1 skinning
}
#else
#define TYRA_PC_NO_VU(name) u32 name##_CodeStart[1], name##_CodeEnd[1];
#endif

TYRA_PC_NO_VU(DynPipVU1_C)
TYRA_PC_NO_VU(DynPipVU1_D)
TYRA_PC_NO_VU(DynPipVU1_TC)
TYRA_PC_NO_VU(DynPipVU1_TD)
#if !defined(NXDK)
TYRA_PC_NO_VU(StaPipQuantizedDecode)
TYRA_PC_NO_VU(StaPipVU1SkinDecode)  // TyraX: VU1 skinning (never runs here)
#endif
TYRA_PC_NO_VU(StaPipVU1AsIs_TCE)
TYRA_PC_NO_VU(StaPipVU1As_Is_C)
TYRA_PC_NO_VU(StaPipVU1As_Is_D_FOLD)
TYRA_PC_NO_VU(StaPipVU1As_Is_TC)
TYRA_PC_NO_VU(StaPipVU1As_Is_TD_FOLD)
TYRA_PC_NO_VU(StaPipVU1Billboard_C)
TYRA_PC_NO_VU(StaPipVU1Billboard_T)
TYRA_PC_NO_VU(StaPipVU1Billboard_G)
TYRA_PC_NO_VU(StaPipVU1Clip_C_FOLD)
TYRA_PC_NO_VU(StaPipVU1Clip_TC_FOLD)
TYRA_PC_NO_VU(StaPipVU1Cull_C)
TYRA_PC_NO_VU(StaPipVU1Cull_D_FOLD)
TYRA_PC_NO_VU(StaPipVU1Cull_TC)
TYRA_PC_NO_VU(StaPipVU1Cull_TCE_ENVN)
TYRA_PC_NO_VU(StaPipVU1Cull_TD_FOLD)
TYRA_PC_NO_VU(VU1BlocksAsIs)
TYRA_PC_NO_VU(VU1BlocksCull)
TYRA_PC_NO_VU(VU1DrawFinish)
