#pragma once

namespace Chaos::Overlay
{
	// Draws the HUD into Elden Ring's DirectX 12 frames: hooks IDXGISwapChain::Present / Present1 and
	// ResizeBuffers, and ID3D12CommandQueue::ExecuteCommandLists to find the queue the game presents with.
	// Call once the game window exists.
	bool Install();
}
