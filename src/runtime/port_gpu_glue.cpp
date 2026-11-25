// What PsyCross's core (PsyX_main.cpp) expects from its OpenGL renderer, which the PC port
// replaces with the software GPU in port_gpu.c.
extern "C" {
int PortGpuInitWindow(const char *title, int w, int h, int fullscreen);
void PortGpuDumpVram(const char *path);
int g_cfg_bilinearFiltering = 0;
int g_cfg_pgxpZBuffer = 0;
int g_cfg_pgxpTextureCorrection = 0;
void *glad_glReadPixels = 0;
void GR_SwapWindow() {}
void GR_StoreFrameBuffer(int, int, int, int) {}
void GR_Clear(int, int, int, int, unsigned char, unsigned char, unsigned char) {}
void GR_SaveVRAM(const char *name, int, int, int, int, int) { PortGpuDumpVram("VRAM.PPM"); }
}

int GR_InitialiseRender(char *windowName, int width, int height, int fullscreen)
{
    return PortGpuInitWindow(windowName, width, height, fullscreen);
}
int GR_InitialisePSX() { return 1; }
void GR_ResetDevice() {}
void GR_Shutdown() {}
void GR_BeginScene() {}
void GR_EndScene() {}
void GR_UpdateSwapIntervalState(int) {}
