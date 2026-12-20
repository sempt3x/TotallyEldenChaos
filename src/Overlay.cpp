#include "Overlay.h"

#include "Controller.h"
#include "CrashLog.h"
#include "HUD.h"

#include <Windows.h>

#include <d3d12.h>
#include <dxgi1_4.h>
#include <imgui.h>
#include <imgui_impl_dx12.h>
#include <MinHook.h>

namespace Chaos::Overlay
{
	namespace
	{
		using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain3*, UINT, UINT);
		using Present1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain3*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);
		using ResizeBuffersFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain3*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
		using ResizeBuffers1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain3*, UINT, UINT, UINT, DXGI_FORMAT, UINT, const UINT*, IUnknown* const*);
		using ExecuteCommandListsFn = void(STDMETHODCALLTYPE*)(ID3D12CommandQueue*, UINT, ID3D12CommandList* const*);

		PresentFn             g_present{ nullptr };
		Present1Fn            g_present1{ nullptr };
		ResizeBuffersFn       g_resizeBuffers{ nullptr };
		ResizeBuffers1Fn      g_resizeBuffers1{ nullptr };
		ExecuteCommandListsFn g_executeCommandLists{ nullptr };

		struct Frame
		{
			ID3D12CommandAllocator*     allocator{ nullptr };
			ID3D12Resource*             backBuffer{ nullptr };
			D3D12_CPU_DESCRIPTOR_HANDLE rtv{};
			UINT64                      fenceValue{ 0 };
		};

		// SRV descriptors for ImGui's textures (font atlas pages)
		struct SrvAllocator
		{
			ID3D12DescriptorHeap* heap{ nullptr };
			UINT                  increment{ 0 };
			std::vector<int>      free;

			void Create(ID3D12DescriptorHeap* a_heap, UINT a_increment, int a_count)
			{
				heap = a_heap;
				increment = a_increment;
				free.clear();
				for (int i = a_count - 1; i >= 0; --i) {
					free.push_back(i);
				}
			}

			void Alloc(D3D12_CPU_DESCRIPTOR_HANDLE* a_cpu, D3D12_GPU_DESCRIPTOR_HANDLE* a_gpu)
			{
				const int index = free.empty() ? 0 : free.back();
				if (!free.empty()) {
					free.pop_back();
				}
				a_cpu->ptr = heap->GetCPUDescriptorHandleForHeapStart().ptr + static_cast<SIZE_T>(index) * increment;
				a_gpu->ptr = heap->GetGPUDescriptorHandleForHeapStart().ptr + static_cast<UINT64>(index) * increment;
			}

			void Free(D3D12_CPU_DESCRIPTOR_HANDLE a_cpu)
			{
				free.push_back(static_cast<int>((a_cpu.ptr - heap->GetCPUDescriptorHandleForHeapStart().ptr) / increment));
			}
		};

		struct State
		{
			std::atomic<ID3D12CommandQueue*> queue{ nullptr };
			std::atomic<DWORD>               presentThread{ 0 };
			std::atomic<int>                 framesWithoutQueue{ 0 };

			ID3D12Device*              device{ nullptr };
			ID3D12DescriptorHeap*      rtvHeap{ nullptr };
			ID3D12DescriptorHeap*      srvHeap{ nullptr };
			ID3D12GraphicsCommandList* commandList{ nullptr };
			ID3D12Fence*               fence{ nullptr };
			HANDLE                     fenceEvent{ nullptr };
			UINT64                     fenceValue{ 0 };
			std::vector<Frame>         frames;
			SrvAllocator               srv;
			DXGI_FORMAT                format{ DXGI_FORMAT_UNKNOWN };
			bool                       imgui{ false };
			bool                       buffersReady{ false };
			bool                       failed{ false };
			HWND                       window{ nullptr };
			HUD                        hud;
			std::chrono::steady_clock::time_point lastFrame{};
		};

		State&     g = *new State{};  // never destroyed: the game may present while the process exits
		std::mutex g_renderLock;
		thread_local bool t_inPresent = false;

		template <class T>
		void SafeRelease(T*& a_ptr)
		{
			if (a_ptr) {
				a_ptr->Release();
				a_ptr = nullptr;
			}
		}

		void WaitForGpu()
		{
			const auto queue = g.queue.load();
			if (!queue || !g.fence) {
				return;
			}
			const UINT64 value = ++g.fenceValue;
			if (SUCCEEDED(queue->Signal(g.fence, value)) && g.fence->GetCompletedValue() < value) {
				g.fence->SetEventOnCompletion(value, g.fenceEvent);
				::WaitForSingleObject(g.fenceEvent, 2000);
			}
		}

		void ReleaseBuffers()
		{
			if (!g.buffersReady) {
				return;
			}
			WaitForGpu();
			for (auto& frame : g.frames) {
				SafeRelease(frame.backBuffer);
			}
			g.buffersReady = false;
		}

		bool CreateBuffers(IDXGISwapChain3* a_swapChain)
		{
			DXGI_SWAP_CHAIN_DESC desc{};
			if (FAILED(a_swapChain->GetDesc(&desc))) {
				return false;
			}
			if (desc.BufferCount != g.frames.size()) {
				// buffer count changed: allocators and RTV heap must match it
				return false;
			}
			const UINT rtvSize = g.device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
			auto       handle = g.rtvHeap->GetCPUDescriptorHandleForHeapStart();
			for (UINT i = 0; i < desc.BufferCount; ++i) {
				auto& frame = g.frames[i];
				if (FAILED(a_swapChain->GetBuffer(i, IID_PPV_ARGS(&frame.backBuffer)))) {
					return false;
				}
				frame.rtv = handle;
				g.device->CreateRenderTargetView(frame.backBuffer, nullptr, frame.rtv);
				handle.ptr += rtvSize;
			}
			g.buffersReady = true;
			return true;
		}

		void ReleaseAll()
		{
			ReleaseBuffers();
			if (g.imgui) {
				ImGui_ImplDX12_Shutdown();
				ImGui::DestroyContext();
				g.imgui = false;
			}
			for (auto& frame : g.frames) {
				SafeRelease(frame.allocator);
			}
			g.frames.clear();
			SafeRelease(g.commandList);
			SafeRelease(g.rtvHeap);
			SafeRelease(g.srvHeap);
			SafeRelease(g.fence);
			SafeRelease(g.device);
		}

		bool InitRenderer(IDXGISwapChain3* a_swapChain)
		{
			DXGI_SWAP_CHAIN_DESC desc{};
			if (FAILED(a_swapChain->GetDesc(&desc)) || FAILED(a_swapChain->GetDevice(IID_PPV_ARGS(&g.device)))) {
				logger::error("Overlay: swap chain has no D3D12 device");
				return false;
			}
			g.window = desc.OutputWindow;
			g.format = desc.BufferDesc.Format;
			Controller::Get().SetGameWindow(g.window);

			D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{ D3D12_DESCRIPTOR_HEAP_TYPE_RTV, desc.BufferCount, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0 };
			D3D12_DESCRIPTOR_HEAP_DESC srvDesc{ D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 64, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0 };
			if (FAILED(g.device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(&g.rtvHeap))) ||
				FAILED(g.device->CreateDescriptorHeap(&srvDesc, IID_PPV_ARGS(&g.srvHeap)))) {
				logger::error("Overlay: could not create descriptor heaps");
				return false;
			}
			g.srv.Create(g.srvHeap, g.device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV), 64);

			g.frames.resize(desc.BufferCount);
			for (auto& frame : g.frames) {
				if (FAILED(g.device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&frame.allocator)))) {
					logger::error("Overlay: could not create command allocators");
					return false;
				}
			}
			if (FAILED(g.device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g.frames[0].allocator, nullptr, IID_PPV_ARGS(&g.commandList))) ||
				FAILED(g.commandList->Close())) {
				logger::error("Overlay: could not create the command list");
				return false;
			}
			if (FAILED(g.device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g.fence)))) {
				logger::error("Overlay: could not create a fence");
				return false;
			}
			g.fenceEvent = ::CreateEventW(nullptr, FALSE, FALSE, nullptr);
			if (!CreateBuffers(a_swapChain)) {
				logger::error("Overlay: could not get the back buffers");
				return false;
			}

			IMGUI_CHECKVERSION();
			ImGui::CreateContext();
			auto& io = ImGui::GetIO();
			io.IniFilename = nullptr;
			io.LogFilename = nullptr;
			io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange | ImGuiConfigFlags_NoMouse | ImGuiConfigFlags_NoKeyboard;
			io.BackendPlatformName = "TotallyEldenChaos";

			ImGui_ImplDX12_InitInfo info;
			info.Device = g.device;
			info.CommandQueue = g.queue.load();
			info.NumFramesInFlight = static_cast<int>(desc.BufferCount);
			info.RTVFormat = g.format;
			info.DSVFormat = DXGI_FORMAT_UNKNOWN;
			info.SrvDescriptorHeap = g.srvHeap;
			info.SrvDescriptorAllocFn = [](ImGui_ImplDX12_InitInfo*, D3D12_CPU_DESCRIPTOR_HANDLE* a_cpu, D3D12_GPU_DESCRIPTOR_HANDLE* a_gpu) {
				g.srv.Alloc(a_cpu, a_gpu);
			};
			info.SrvDescriptorFreeFn = [](ImGui_ImplDX12_InitInfo*, D3D12_CPU_DESCRIPTOR_HANDLE a_cpu, D3D12_GPU_DESCRIPTOR_HANDLE) { g.srv.Free(a_cpu); };
			if (!ImGui_ImplDX12_Init(&info)) {
				logger::error("Overlay: ImGui DX12 backend failed to start");
				ImGui::DestroyContext();
				return false;
			}
			g.imgui = true;
			g.hud.LoadFonts();
			g.lastFrame = std::chrono::steady_clock::now();
			logger::info("Overlay: ready ({} buffers, format {}, {}x{})", desc.BufferCount, static_cast<int>(g.format), desc.BufferDesc.Width,
				desc.BufferDesc.Height);
			return true;
		}

		void RenderFrame(IDXGISwapChain3* a_swapChain)
		{
			if (g.failed) {
				return;
			}
			const auto queue = g.queue.load();
			if (!queue) {
				return;
			}
			if (!g.imgui) {
				if (!InitRenderer(a_swapChain)) {
					g.failed = true;
					ReleaseAll();
					return;
				}
			}
			if (!g.buffersReady && !CreateBuffers(a_swapChain)) {
				// the buffer count changed: start over with matching resources
				logger::info("Overlay: swap chain changed, recreating the renderer");
				ReleaseAll();
				return;
			}

			DXGI_SWAP_CHAIN_DESC desc{};
			a_swapChain->GetDesc(&desc);
			const UINT index = a_swapChain->GetCurrentBackBufferIndex();
			if (index >= g.frames.size()) {
				return;
			}
			auto& frame = g.frames[index];

			// the allocator of this back buffer may still be in use by the GPU
			if (g.fence->GetCompletedValue() < frame.fenceValue) {
				g.fence->SetEventOnCompletion(frame.fenceValue, g.fenceEvent);
				::WaitForSingleObject(g.fenceEvent, 1000);
			}

			const auto  now = std::chrono::steady_clock::now();
			const float delta = std::clamp(std::chrono::duration<float>(now - g.lastFrame).count(), 0.0001f, 0.25f);
			g.lastFrame = now;

			auto&       io = ImGui::GetIO();
			const float width = static_cast<float>(desc.BufferDesc.Width);
			const float height = static_cast<float>(desc.BufferDesc.Height);
			io.DisplaySize = { width, height };
			io.DeltaTime = delta;

			ImGui_ImplDX12_NewFrame();
			ImGui::NewFrame();
			const auto snapshot = Controller::Get().GetSnapshot();
			g.hud.Draw(ImGui::GetBackgroundDrawList(), snapshot, width, height, delta);
			ImGui::Render();

			frame.allocator->Reset();
			g.commandList->Reset(frame.allocator, nullptr);

			D3D12_RESOURCE_BARRIER barrier{};
			barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			barrier.Transition.pResource = frame.backBuffer;
			barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
			barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
			barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
			g.commandList->ResourceBarrier(1, &barrier);
			g.commandList->OMSetRenderTargets(1, &frame.rtv, FALSE, nullptr);
			ID3D12DescriptorHeap* heaps[] = { g.srvHeap };
			g.commandList->SetDescriptorHeaps(1, heaps);
			ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), g.commandList);
			barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
			barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
			g.commandList->ResourceBarrier(1, &barrier);
			g.commandList->Close();

			ID3D12CommandList* lists[] = { g.commandList };
			g_executeCommandLists(queue, 1, lists);  // the original, not our hook
			frame.fenceValue = ++g.fenceValue;
			queue->Signal(g.fence, frame.fenceValue);
		}

		void OnPresent(IDXGISwapChain3* a_swapChain)
		{
			if (t_inPresent) {
				return;  // Present1 called through Present (or the other way round)
			}
			t_inPresent = true;
			g.presentThread = ::GetCurrentThreadId();
			if (!g.queue.load()) {
				++g.framesWithoutQueue;
			}
			{
				std::scoped_lock lock(g_renderLock);
				try {
					const CrashLog::Scope step("Drawing HUD");
					RenderFrame(a_swapChain);
				} catch (...) {  // /EHa: also access violations
					logger::critical("Overlay: rendering failed, the HUD is switched off");
					g.failed = true;
				}
			}
		}

		HRESULT STDMETHODCALLTYPE HookPresent(IDXGISwapChain3* a_swapChain, UINT a_sync, UINT a_flags)
		{
			const bool outer = !t_inPresent;
			if (!(a_flags & DXGI_PRESENT_TEST)) {
				OnPresent(a_swapChain);
			}
			const auto result = g_present(a_swapChain, a_sync, a_flags);
			if (outer) {
				t_inPresent = false;
			}
			return result;
		}

		HRESULT STDMETHODCALLTYPE HookPresent1(IDXGISwapChain3* a_swapChain, UINT a_sync, UINT a_flags, const DXGI_PRESENT_PARAMETERS* a_params)
		{
			const bool outer = !t_inPresent;
			if (!(a_flags & DXGI_PRESENT_TEST)) {
				OnPresent(a_swapChain);
			}
			const auto result = g_present1(a_swapChain, a_sync, a_flags, a_params);
			if (outer) {
				t_inPresent = false;
			}
			return result;
		}

		HRESULT STDMETHODCALLTYPE HookResizeBuffers(IDXGISwapChain3* a_swapChain, UINT a_count, UINT a_width, UINT a_height, DXGI_FORMAT a_format, UINT a_flags)
		{
			{
				std::scoped_lock lock(g_renderLock);
				ReleaseBuffers();  // the swap chain cannot resize while we hold its buffers
				if (a_count != 0 && a_count != g.frames.size() && g.imgui) {
					ReleaseAll();
				}
			}
			return g_resizeBuffers(a_swapChain, a_count, a_width, a_height, a_format, a_flags);
		}

		HRESULT STDMETHODCALLTYPE HookResizeBuffers1(IDXGISwapChain3* a_swapChain, UINT a_count, UINT a_width, UINT a_height, DXGI_FORMAT a_format,
			UINT a_flags, const UINT* a_nodeMasks, IUnknown* const* a_queues)
		{
			{
				std::scoped_lock lock(g_renderLock);
				ReleaseBuffers();
				if (a_count != 0 && a_count != g.frames.size() && g.imgui) {
					ReleaseAll();
				}
			}
			return g_resizeBuffers1(a_swapChain, a_count, a_width, a_height, a_format, a_flags, a_nodeMasks, a_queues);
		}

		// The game's direct queue: the one that submits work on the thread that presents. If that never
		// matches (some engines present from another thread), any direct queue is taken after a while.
		void STDMETHODCALLTYPE HookExecuteCommandLists(ID3D12CommandQueue* a_queue, UINT a_count, ID3D12CommandList* const* a_lists)
		{
			if (!g.queue.load() && a_queue->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT) {
				const auto presentThread = g.presentThread.load();
				if ((presentThread != 0 && presentThread == ::GetCurrentThreadId()) || g.framesWithoutQueue.load() > 120) {
					a_queue->AddRef();
					ID3D12CommandQueue* expected = nullptr;
					if (g.queue.compare_exchange_strong(expected, a_queue)) {
						logger::info("Overlay: found the game's command queue");
					} else {
						a_queue->Release();
					}
				}
			}
			g_executeCommandLists(a_queue, a_count, a_lists);
		}

		template <class T>
		bool Hook(void* a_target, void* a_detour, T& a_original, const char* a_name)
		{
			const auto status = MH_CreateHook(a_target, a_detour, reinterpret_cast<void**>(&a_original));
			if (status != MH_OK) {
				logger::error("Overlay: hooking {} failed ({})", a_name, MH_StatusToString(status));
				return false;
			}
			return true;
		}
	}

	bool Install()
	{
		// a hidden window and a throwaway device + swap chain, only to read the function addresses
		WNDCLASSEXW wc{ sizeof(wc), CS_HREDRAW | CS_VREDRAW, ::DefWindowProcW, 0, 0, ::GetModuleHandleW(nullptr), nullptr, nullptr, nullptr, nullptr,
			L"TotallyEldenChaosDummy", nullptr };
		::RegisterClassExW(&wc);
		HWND window = ::CreateWindowExW(0, wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, nullptr, nullptr, wc.hInstance, nullptr);

		bool                ok = false;
		ID3D12Device*       device = nullptr;
		ID3D12CommandQueue* queue = nullptr;
		IDXGIFactory4*      factory = nullptr;
		IDXGISwapChain1*    swapChain1 = nullptr;
		IDXGISwapChain3*    swapChain = nullptr;
		do {
			if (!window) {
				logger::error("Overlay: could not create a helper window");
				break;
			}
			if (FAILED(::D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) {
				logger::error("Overlay: D3D12CreateDevice failed");
				break;
			}
			D3D12_COMMAND_QUEUE_DESC queueDesc{ D3D12_COMMAND_LIST_TYPE_DIRECT, 0, D3D12_COMMAND_QUEUE_FLAG_NONE, 0 };
			if (FAILED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))) || FAILED(::CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
				logger::error("Overlay: could not create a command queue / DXGI factory");
				break;
			}
			DXGI_SWAP_CHAIN_DESC1 desc{};
			desc.BufferCount = 2;
			desc.Width = 100;
			desc.Height = 100;
			desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
			desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
			desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
			desc.SampleDesc.Count = 1;
			if (FAILED(factory->CreateSwapChainForHwnd(queue, window, &desc, nullptr, nullptr, &swapChain1)) ||
				FAILED(swapChain1->QueryInterface(IID_PPV_ARGS(&swapChain)))) {
				logger::error("Overlay: could not create a swap chain");
				break;
			}

			auto** swapVtable = *reinterpret_cast<void***>(swapChain);
			auto** queueVtable = *reinterpret_cast<void***>(queue);

			const auto init = MH_Initialize();
			if (init != MH_OK && init != MH_ERROR_ALREADY_INITIALIZED) {
				logger::error("Overlay: MinHook failed to start");
				break;
			}
			ok = Hook(swapVtable[8], reinterpret_cast<void*>(&HookPresent), g_present, "Present") &&
			     Hook(swapVtable[22], reinterpret_cast<void*>(&HookPresent1), g_present1, "Present1") &&
			     Hook(swapVtable[13], reinterpret_cast<void*>(&HookResizeBuffers), g_resizeBuffers, "ResizeBuffers") &&
			     Hook(swapVtable[39], reinterpret_cast<void*>(&HookResizeBuffers1), g_resizeBuffers1, "ResizeBuffers1") &&
			     Hook(queueVtable[10], reinterpret_cast<void*>(&HookExecuteCommandLists), g_executeCommandLists, "ExecuteCommandLists");
			if (ok && MH_EnableHook(MH_ALL_HOOKS) != MH_OK) {
				logger::error("Overlay: enabling the hooks failed");
				ok = false;
			}
		} while (false);

		SafeRelease(swapChain);
		SafeRelease(swapChain1);
		SafeRelease(factory);
		SafeRelease(queue);
		SafeRelease(device);
		if (window) {
			::DestroyWindow(window);
		}
		::UnregisterClassW(wc.lpszClassName, wc.hInstance);

		logger::info("Overlay: {}", ok ? "hooks installed (DirectX 12)" : "not available, the mod runs without HUD");
		return ok;
	}
}
