/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

MAIN.C: what a game links (online_netplay.cpp, online_net.c, the SDK's
xnet.lib), alone on a console. It joins a room by itself (test/partner.c hosts
it) for a minute and a half, then goes back to the dashboard. The screen's
color is how it is doing:

  blue starting the network    yellow joining    green connected to the host
  red  it failed (the shade darkens and brightens, so that a hang shows) */

#include <xtl.h>

#include "../online_net.h"

#define np_poll online_np_poll
#define np_send online_np_send
#include "../../test/tester.h"

static netplay net;
static tester test;
static np_config config;

static void show(IDirect3DDevice8 *device, int red, int green, int blue)
{
	int wave = (int)(GetTickCount() / 8 % 256), level = 96 + (wave < 128 ? wave : 255 - wave);

	IDirect3DDevice8_Clear(device, 0, NULL, D3DCLEAR_TARGET,
		D3DCOLOR_XRGB(red * level / 255, green * level / 255, blue * level / 255), 1.0f, 0);
	IDirect3DDevice8_Present(device, NULL, NULL, NULL, NULL);
}

void __cdecl main(void)
{
	static const uint8_t fallback[4] = { 0, 0, 0, 0 };
	D3DPRESENT_PARAMETERS present;
	IDirect3D8 *direct3d = Direct3DCreate8(D3D_SDK_VERSION);
	IDirect3DDevice8 *device = NULL;
	DWORD start = GetTickCount(), pressed = 0, now;
	int begun = 0, state;
	LAUNCH_DATA launch;

	memset(&present, 0, sizeof(present));
	present.BackBufferWidth = 640;
	present.BackBufferHeight = 480;
	present.BackBufferFormat = D3DFMT_X8R8G8B8;
	present.BackBufferCount = 1;
	present.SwapEffect = D3DSWAPEFFECT_DISCARD;
	present.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_ONE;
	IDirect3D8_CreateDevice(direct3d, 0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &present, &device);

	state = online_net_start(TESTER_SERVER, TESTER_PORT, fallback, 0);
	while ((now = GetTickCount()) - start < 90000)
	{
		state = online_net_poll();
		if (state == ONLINE_NET_READY && !begun)
		{
			void *work = malloc(NP_WORK_SIZE);

			online_net_config(&config);
			config.title = TESTER_TITLE;
			config.build = TESTER_BUILD;
			config.players = 2;
			begun = work && online_np_join(&net, &config, work, AUTO_JOIN) ? 1 : -1;
			free(work);
		}
		if (begun == 1)
		{
			int phase = (int)(now / 4 % 2000);

			test.x = phase < 1000 ? phase : 2000 - phase;
			test.y = 500;
			if (test.ready && now - pressed >= 1000)
			{
				pressed = now;
				tester_press(&test);
			}
			tester_run(&test, &net, now);
		}
		if (state > ONLINE_NET_READY || begun < 0 || test.failed)
			show(device, 1, 0, 0);
		else if (test.peers[0].here && !test.peers[0].bad)
			show(device, 0, 1, 0);
		else if (begun)
			show(device, 1, 1, 0);
		else
			show(device, 0, 0, 1);
	}
	if (begun == 1)
		online_np_leave(&net);
	online_net_stop();
	memset(&launch, 0, sizeof(launch));
	XLaunchNewImage(NULL, &launch);
}
