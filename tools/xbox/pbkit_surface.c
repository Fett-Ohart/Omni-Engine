/* TYRAX_PBKIT_SURFACE: appended to nxdk's pbkit.c by tools/xbox/pbkit_surface.py.
 *
 * pbkit only draws into its own frame buffers (pb_target_back_buffer /
 * pb_target_extra_buffer), all the size of the screen. TyraX Omni's
 * anti-aliasing (docs/xbox-target.md, "Anti-aliasing") draws the frame
 * into a bigger multisampled surface first, so this points the GPU's colour
 * and depth at any surface: the two DMA objects are rebased on it (as
 * set_draw_buffer does for pbkit's buffers) and the surface format carries
 * the anti-aliasing mode. `aa` is NV097_SET_SURFACE_FORMAT_ANTI_ALIASING_*.
 * `width`/`height` are the LOGICAL size (the GPU scales by the AA mode);
 * the memory behind it is the scaled size, `pitch` bytes a row;
 * `stored_height` is the scaled height (the DMA limits). */
void pb_target_surface(DWORD color_addr, DWORD zeta_addr, DWORD width,
                       DWORD height, DWORD pitch, DWORD zpitch,
                       DWORD stored_height, DWORD aa)
{
    uint32_t *p;
    DWORD dma_flags = DMA_CLASS_3D | 0x0000B000;
    DWORD dma_addr, dma_limit;

    dma_addr = (color_addr & 0x03FFFFFF) | 3;
    dma_limit = stored_height * pitch - 1;
    p = pb_begin();
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_WAIT_MAKESPACE, 0);
    p = pb_push2(p, NV20_TCL_PRIMITIVE_3D_PARAMETER_A, NV_PRAMIN + (pb_DmaChID9Inst << 4) + 0x08, dma_addr);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_FIRE_INTERRUPT, PB_SETOUTER);
    p = pb_push2(p, NV20_TCL_PRIMITIVE_3D_PARAMETER_A, NV_PRAMIN + (pb_DmaChID9Inst << 4) + 0x0C, dma_addr);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_FIRE_INTERRUPT, PB_SETOUTER);
    p = pb_push2(p, NV20_TCL_PRIMITIVE_3D_PARAMETER_A, NV_PRAMIN + (pb_DmaChID9Inst << 4) + 0x00, dma_flags);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_FIRE_INTERRUPT, PB_SETOUTER);
    p = pb_push2(p, NV20_TCL_PRIMITIVE_3D_PARAMETER_A, NV_PRAMIN + (pb_DmaChID9Inst << 4) + 0x04, dma_limit);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_FIRE_INTERRUPT, PB_SETOUTER);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_SET_OBJECT3, 9);
    pb_end(p);

    dma_addr = (zeta_addr & 0x03FFFFFF) | 3;
    dma_limit = stored_height * zpitch - 1;
    p = pb_begin();
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_WAIT_MAKESPACE, 0);
    p = pb_push2(p, NV20_TCL_PRIMITIVE_3D_PARAMETER_A, NV_PRAMIN + (pb_DmaChID10Inst << 4) + 0x08, dma_addr);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_FIRE_INTERRUPT, PB_SETOUTER);
    p = pb_push2(p, NV20_TCL_PRIMITIVE_3D_PARAMETER_A, NV_PRAMIN + (pb_DmaChID10Inst << 4) + 0x0C, dma_addr);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_FIRE_INTERRUPT, PB_SETOUTER);
    p = pb_push2(p, NV20_TCL_PRIMITIVE_3D_PARAMETER_A, NV_PRAMIN + (pb_DmaChID10Inst << 4) + 0x00, dma_flags);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_FIRE_INTERRUPT, PB_SETOUTER);
    p = pb_push2(p, NV20_TCL_PRIMITIVE_3D_PARAMETER_A, NV_PRAMIN + (pb_DmaChID10Inst << 4) + 0x04, dma_limit);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_FIRE_INTERRUPT, PB_SETOUTER);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_SET_OBJECT4, 10);
    pb_end(p);
    /* Unlike set_draw_buffer this leaves the depth/stencil test enables
     * alone (pbGL owns them) and does not touch pb_DepthStencilLast: pbkit
     * still thinks its own depth buffer is bound, so its pb_target_back_buffer
     * (at every swap) only moves the colour. Point depth back with
     * pb_target_back_surface before handing the GPU to pbkit again. */

    p = pb_begin();
    p = pb_push3(p, NV20_TCL_PRIMITIVE_3D_BUFFER_PITCH, (zpitch << 16) | (pitch & 0xFFFF), 0, 0);
    p = pb_push2(p, NV20_TCL_PRIMITIVE_3D_VIEWPORT_HORIZ, width << 16, height << 16);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_W_YUV_FPZ_FLAGS, 0x00110001);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_BUFFER_FORMAT, pb_GPUFrameBuffersFormat | pb_FBVFlag | ((aa & 0xF) << 12));
    pb_end(p);
}

/* pbkit's current back buffer and its own depth buffer, no anti-aliasing:
 * what pb_target_back_buffer would bind with a fresh depth state. */
void pb_target_back_surface(void)
{
    pb_target_surface(pb_FBAddr[pb_back_index], pb_DSAddr,
                      pb_FrameBuffersWidth, pb_FrameBuffersHeight,
                      pb_FrameBuffersPitch, pb_DepthStencilPitch,
                      pb_FrameBuffersHeight, 0);
}
