#include "psx/libetc.h"

#include "../PsyX_main.h"
#include "PsyX/PsyX_public.h"

#include <SDL_timer.h>

#ifdef DEBUG
char scratchData[4096 + 8];
char* _scratchData = scratchData + 4;
#else
char scratchData[4096];
char* _scratchData = scratchData;
#endif

void(*vsync_callback)(void) = NULL;

int StopCallback(void)
{
	PSYX_UNIMPLEMENTED();
	return 0;
}

int ResetCallback(void)
{
	int old = (int)vsync_callback;
	vsync_callback = NULL;
	return old;
}

int VSync(int mode)
{
	if (mode < 0)
	{
		// don't wait but still return vblank count
		return PsyX_Sys_GetVBlankCount();
	}

	// lain-pc: PsyCross polls the keyboard, controllers and window only when asked; every game
	// loop waits for the vertical blank, so poll there.
	PsyX_UpdateInput();

	// lain-pc: the software GPU scans the display area out to the window
	{
		extern void PortGpuPresent(void);
		PortGpuPresent();
	}

	// lain-pc: a frame lasts as many blanks as its work took on the console (port_timing.c)
	{
		extern int PortFrameVBlanks(void);
		int fields = PortFrameVBlanks();
		if (mode == 0)
		{
			PsyX_WaitForTimestep(fields);
		}
		else if (mode > 0)
		{
			// VSync(n) waits n vertical blanks
			PsyX_WaitForTimestep(mode > fields ? mode : fields);
		}
	}

	return PsyX_Sys_GetVBlankCount();
}

int VSyncCallback(void(*f)(void))
{
	int old = (int)vsync_callback;
	vsync_callback = f;
	return old;
}

int SetVideoMode(int mode)
{
#ifdef DEBUG
	// debug marks for overflow cheks
	*(uint*)&scratchData[0] = 0xdeadb33f;
	*(uint*)&scratchData[4096 + 4] = 0xdeadb33f;
#endif
	
	return PsyX_Sys_SetVMode(mode);
}

int GetVideoMode()
{
	return g_vmode;
}

void PadInit(int mode)
{
	PSYX_UNIMPLEMENTED();

	// TODO: call PadInitDirect
}

u_int PadRead(int id)
{
	PSYX_UNIMPLEMENTED();
	
	// TODO: return pad data as u_int
	return 0;
}

void PadStop(void)
{
	PSYX_UNIMPLEMENTED();

	// TODO: stop pad reads
}