/* Templar: No Misgivings
 *
 * How many frames may wait for the display at once (see frame-queue.h).
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "platform/frame-queue.h"

#include <SDL3/SDL.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#endif

namespace Templar {

#ifdef _WIN32
namespace {

// SDL makes its swap chain with two buffers and only ever resizes it keeping
// that count (ResizeBuffers with a count of 0), with its own view of the back
// buffer held in between, so the count can't be changed from outside. Instead
// IDXGISwapChain::ResizeBuffers is wrapped (its slot in the interface's
// table, as overlays do) to give the count wanted when SDL asks to keep it,
// and SDL is made to resize (the window's pixel size "changed").
typedef HRESULT(STDMETHODCALLTYPE *ResizeBuffersFn)(IDXGISwapChain *, UINT, UINT, UINT, DXGI_FORMAT, UINT);
const int kResizeBuffersSlot = 13; // IUnknown 3, IDXGIObject 4, IDXGIDeviceSubObject 1, then Present ... ResizeBuffers
ResizeBuffersFn g_resizeBuffers = nullptr;
UINT g_wantBuffers = 0; // 0: as asked

HRESULT STDMETHODCALLTYPE resizeBuffers(IDXGISwapChain *sc, UINT count, UINT w, UINT h, DXGI_FORMAT format, UINT flags) {
	if (count == 0 && g_wantBuffers)
		count = g_wantBuffers;
	return g_resizeBuffers(sc, count, w, h, format, flags);
}

bool wrapResizeBuffers(IDXGISwapChain *sc) {
	if (g_resizeBuffers)
		return true;
	void **table = *(void ***)sc;
	DWORD old;
	if (!VirtualProtect(&table[kResizeBuffersSlot], sizeof(void *), PAGE_READWRITE, &old))
		return false;
	g_resizeBuffers = (ResizeBuffersFn)table[kResizeBuffersSlot];
	table[kResizeBuffersSlot] = (void *)&resizeBuffers;
	VirtualProtect(&table[kResizeBuffersSlot], sizeof(void *), old, &old);
	FlushInstructionCache(GetCurrentProcess(), &table[kResizeBuffersSlot], sizeof(void *));
	return true;
}

bool setFrameLatency(IUnknown *device, UINT frames) {
	IDXGIDevice1 *dxgi = nullptr;
	if (FAILED(device->QueryInterface(__uuidof(IDXGIDevice1), (void **)&dxgi)) || !dxgi)
		return false;
	const bool ok = SUCCEEDED(dxgi->SetMaximumFrameLatency(frames));
	dxgi->Release();
	return ok;
}

} // namespace
#endif

bool setBfiFrameQueue(SDL_Renderer *renderer, SDL_Window *window, bool bfi) {
#ifdef _WIN32
	const SDL_PropertiesID props = SDL_GetRendererProperties(renderer);
	IUnknown *device = (IUnknown *)SDL_GetPointerProperty(props, SDL_PROP_RENDERER_D3D11_DEVICE_POINTER, nullptr);
	IDXGISwapChain *sc = (IDXGISwapChain *)SDL_GetPointerProperty(props, SDL_PROP_RENDERER_D3D11_SWAPCHAIN_POINTER, nullptr);
	if (!device || !sc)
		return false; // another renderer
	if (!setFrameLatency(device, bfi ? 2 : 1))
		return false;
	DXGI_SWAP_CHAIN_DESC desc;
	const UINT buffers = bfi ? 3 : 2;
	if (FAILED(sc->GetDesc(&desc)) || desc.BufferCount == buffers || !wrapResizeBuffers(sc))
		return true;
	g_wantBuffers = buffers;
	// SDL resizes its swap chain when it sees this.
	SDL_Event e;
	SDL_zero(e);
	e.type = SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED;
	e.window.windowID = SDL_GetWindowID(window);
	SDL_GetWindowSizeInPixels(window, &e.window.data1, &e.window.data2);
	SDL_PushEvent(&e);
	return true;
#else
	(void)renderer;
	(void)window;
	(void)bfi;
	return false;
#endif
}

} // End of namespace Templar
