#define NOMINMAX
#include "DirectXCommon.h"
#include "SrvManager.h"
#include <cassert>
#include <format>
#include <stdexcept>
#include "Logger.h"
#include "StringUtility.h"
#include "thread"
#include "d3dx12.h"
#include <vector>
#include "algorithm"

#include "RadialBlurEffect.h" 
#include "VignettingEffect.h"
#include "WaterRippleEffect.h"
#include "FogEffect.h"
#include "AuraEffect.h"
#include "NoiseEffect.h"
#include "MotionBlurEffect.h"
#include "SpeedLineEffect.h"

#define ALIGN256(size) ((size + 255) & ~255)

using namespace StringUtility;
using namespace Logger;

#pragma comment(lib,"d3d12.lib")
#pragma comment(lib,"dxgi.lib")
#pragma comment(lib, "dxcompiler.lib")

using namespace Microsoft::WRL;

namespace TKM {
	Microsoft::WRL::ComPtr<ID3D12Resource> CreateDepthStencilTextureResource(Microsoft::WRL::ComPtr<ID3D12Device> device, int32_t width, int32_t height) {
		//生成するResourceの設定
		D3D12_RESOURCE_DESC resourceDesc{};
		resourceDesc.Width = width;//Textureの幅
		resourceDesc.Height = height;//Textureの高さ
		resourceDesc.MipLevels = 1;//MipMapの数
		resourceDesc.DepthOrArraySize = 1;//奥行き or 配列Textureの配列数
		resourceDesc.Format = DXGI_FORMAT_R24G8_TYPELESS;//DSVはD24、輪郭線のSRVはR24として同じ深度を参照する
		resourceDesc.SampleDesc.Count = 1;//サンプリングカウント。1固定
		resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;//2次元
		resourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;//DepthStencilとして使う通知

		//利用するHeapの設定
		D3D12_HEAP_PROPERTIES heapProperties{};
		heapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;//VRAM上に作る

		//深度値のクリア設定
		D3D12_CLEAR_VALUE depthClearValue{};
		depthClearValue.DepthStencil.Depth = 1.0f;//1.0f( 最大値 )でクリア
		depthClearValue.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;//Typelessリソースに対して、DSVと同じ形式を指定

		//Resourceの生成
		Microsoft::WRL::ComPtr<ID3D12Resource> resource = nullptr;
		HRESULT hr = device->CreateCommittedResource(
			&heapProperties,//Heapの設定
			D3D12_HEAP_FLAG_NONE,//Heapの特殊な設定。特になし
			&resourceDesc,//Resourceの設定
			D3D12_RESOURCE_STATE_DEPTH_WRITE,//深度値を書き込む状態にしておく
			&depthClearValue,//Clear最適値
			IID_PPV_ARGS(&resource)//作成するResourceポインタへのポインタ
		);
		assert(SUCCEEDED(hr));

		return resource;
	}

	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> DirectXCommon::CreateDescriptorHeap(
		D3D12_DESCRIPTOR_HEAP_TYPE heapType,
		UINT numDescriptors,
		bool shaderVisible) {
		//デスクリプタヒープ設定
		D3D12_DESCRIPTOR_HEAP_DESC descriptorHeapDesc{};
		descriptorHeapDesc.Type = heapType;
		descriptorHeapDesc.NumDescriptors = numDescriptors;
		descriptorHeapDesc.Flags = shaderVisible ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE : D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
		//デスクリプタヒープの生成
		Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> descriptorHeap;
		HRESULT hr = device_->CreateDescriptorHeap(&descriptorHeapDesc, IID_PPV_ARGS(&descriptorHeap));
		assert(SUCCEEDED(hr));

		return descriptorHeap;
	}

	Microsoft::WRL::ComPtr<ID3D12Resource> DirectXCommon::CreateRenderTextureResource(Microsoft::WRL::ComPtr<ID3D12Device> device, int width, int height, DXGI_FORMAT format, const Vector4& clearColor) {
		Microsoft::WRL::ComPtr<ID3D12Resource> resource;

		//生成するResourceの設定
		D3D12_RESOURCE_DESC resourceDesc{};
		resourceDesc.Width = width;//Textureの幅
		resourceDesc.Height = height;//Textureの高さ
		resourceDesc.MipLevels = 1;//MipMapの数
		resourceDesc.DepthOrArraySize = 1;//奥行き or 配列Textureの配列数
		resourceDesc.Format = format;//DepthStencilとして利用可能なフォーマット
		resourceDesc.SampleDesc.Count = 1;//サンプリングカウント。1固定
		resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;//2次元
		resourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;//DepthStencilとして使う通知

		D3D12_HEAP_PROPERTIES heapProperties{};
		heapProperties.Type = D3D12_HEAP_TYPE_DEFAULT; // VRAM

		D3D12_CLEAR_VALUE clearValue; // クリア値設定
		clearValue.Format = format;
		clearValue.Color[0] = clearColor.x;
		clearValue.Color[1] = clearColor.y;
		clearValue.Color[2] = clearColor.z;
		clearValue.Color[3] = clearColor.w;

		HRESULT hr = device->CreateCommittedResource(
			&heapProperties,
			D3D12_HEAP_FLAG_NONE,
			&resourceDesc,
			D3D12_RESOURCE_STATE_RENDER_TARGET,
			&clearValue,
			IID_PPV_ARGS(&resource)
		);
		assert(SUCCEEDED(hr));

		return resource;
	}

	void DirectXCommon::CreateRenderTextureRTV() {
		const Vector4 kRenderTargetClearValue{ 1.0f, 0.0f, 0.0f, 1.0f }; // 赤色でクリア

		// ========= 1枚目：シーン用 RenderTexture =========
		renderTextureResource_ =
			CreateRenderTextureResource(
				device_,
				WindowsAPI::GetClientWidth(),
				WindowsAPI::GetClientHeight(),
				DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
				kRenderTargetClearValue);

		renderTextureResource_->SetName(L"RenderTexture");

		UINT descriptorSize = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

		// RTV: インデックス2に RenderTexture
		rtvHandles_[2] = rtvHeap_->GetCPUDescriptorHandleForHeapStart();
		rtvHandles_[2].ptr += descriptorSize * 2;

		device_->CreateRenderTargetView(
			renderTextureResource_.Get(),
			&rtvDesc_,
			rtvHandles_[2]);

		// ========= 2枚目：ポストエフェクト用 PostEffectTexture =========
		postEffectTextureResource_ =
			CreateRenderTextureResource(
				device_,
				WindowsAPI::GetClientWidth(),
				WindowsAPI::GetClientHeight(),
				DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
				kRenderTargetClearValue);

		postEffectTextureResource_->SetName(L"PostEffectTexture");

		// RTV: インデックス3に PostEffectTexture
		rtvHandles_[3] = rtvHeap_->GetCPUDescriptorHandleForHeapStart();
		rtvHandles_[3].ptr += descriptorSize * 3;

		device_->CreateRenderTargetView(
			postEffectTextureResource_.Get(),
			&rtvDesc_,
			rtvHandles_[3]);

		// ============================
		// SRV を 2つ作成
		// ============================
		assert(srvManager_ && "SrvManager がセットされていません");

		// 1枚目：RenderTexture 用 SRV
		renderTextureSrvIndex_ = srvManager_->Allocate();
		srvManager_->CreateSRVforTexture2D(
			renderTextureSrvIndex_,
			renderTextureResource_.Get(),
			DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
			1);

		// 2枚目：PostEffectTexture 用 SRV
		postEffectSrvIndex_ = srvManager_->Allocate();
		srvManager_->CreateSRVforTexture2D(
			postEffectSrvIndex_,
			postEffectTextureResource_.Get(),
			DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
			1);

		// 3枚目：前フレーム保存用 PreviousFrameTexture
		previousFrameTextureResource_ =
			CreateRenderTextureResource(
				device_,
				WindowsAPI::GetClientWidth(),
				WindowsAPI::GetClientHeight(),
				DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
				kRenderTargetClearValue);

		previousFrameTextureResource_->SetName(L"PreviousFrameTexture");

		// PreviousFrameTexture 用 SRV
		previousFrameSrvIndex_ = srvManager_->Allocate();
		srvManager_->CreateSRVforTexture2D(
			previousFrameSrvIndex_,
			previousFrameTextureResource_.Get(),
			DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
			1);
	}

	void DirectXCommon::ApplyFog(
		ID3D12Resource* inputTex,
		uint32_t        inputSrvIndex,
		ID3D12Resource* outputTex,
		D3D12_CPU_DESCRIPTOR_HANDLE outputRtv) {

		if (!fogInitialized_ || !inputTex || !outputTex) {
			return;
		}

		// ===== 1. 入力テクスチャだけ RT → PS にする =====
		D3D12_RESOURCE_BARRIER barrier{};
		barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
		barrier.Transition.pResource = inputTex;
		barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
		barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
		barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		commandList_->ResourceBarrier(1, &barrier);

		// ===== 2. 出力RTVセット & 描画 =====
		commandList_->OMSetRenderTargets(1, &outputRtv, false, nullptr);

		// パイプライン設定
		commandList_->SetGraphicsRootSignature(fogRootSignature_.Get());
		commandList_->SetPipelineState(fogPipelineState_.Get());
		commandList_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		// SRV ヒープ + t0
		if (srvManager_) {
			ID3D12DescriptorHeap* heaps[] = { srvManager_->GetSrvDescriptorHeap().Get() };
			commandList_->SetDescriptorHeaps(1, heaps);
			srvManager_->SetGraphicsRootDescriptorTable(0, inputSrvIndex);
		}

		// b0: 定数バッファ
		if (fogConstantBuffer_) {
			commandList_->SetGraphicsRootConstantBufferView(
				1, fogConstantBuffer_->GetGPUVirtualAddress());
		}

		// フルスクリーントライアングル
		commandList_->DrawInstanced(3, 1, 0, 0);

		// ===== 3. 入力テクスチャだけ PS → RT に戻す =====
		barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
		commandList_->ResourceBarrier(1, &barrier);
	}

	void DirectXCommon::DrawTextureToSwapchain(
		ID3D12Resource* inputTex,
		uint32_t        inputSrvIndex) {

		assert(copyImageInitialized_ && "InitializeCopyImagePipeline を先に呼んでください");
		assert(inputTex && "入力テクスチャがありません");

		// 入力テクスチャを PixelShaderResource へ
		{
			D3D12_RESOURCE_BARRIER barrier{};
			barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
			barrier.Transition.pResource = inputTex;
			barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
			barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
			barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
			commandList_->ResourceBarrier(1, &barrier);
		}

		// 完成画面の描画先（Debugはゲームビュー、Releaseはバックバッファ）
		D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = GetSceneOutputRTV();
		commandList_->OMSetRenderTargets(1, &rtvHandle, false, nullptr);

		// パイプライン / RootSignature 設定
		commandList_->SetGraphicsRootSignature(copyImageRootSignature_.Get());
		commandList_->SetPipelineState(copyImagePipelineState_.Get());
		commandList_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		// SRV ヒープ + t0
		if (srvManager_) {
			ID3D12DescriptorHeap* heaps[] = { srvManager_->GetSrvDescriptorHeap().Get() };
			commandList_->SetDescriptorHeaps(1, heaps);
			srvManager_->SetGraphicsRootDescriptorTable(0, inputSrvIndex);
		}

		// フルスクリーントライアングル
		commandList_->DrawInstanced(3, 1, 0, 0);

		// 入力テクスチャを RenderTarget 戻し
		{
			D3D12_RESOURCE_BARRIER barrier{};
			barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
			barrier.Transition.pResource = inputTex;
			barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
			barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
			barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
			commandList_->ResourceBarrier(1, &barrier);
		}
	}

	void DirectXCommon::BeginDrawToSwapchain() {

#if defined(_DEBUG) && defined(USE_IMGUI)
		if (debugGameViewTexture_ && debugGameViewState_ != D3D12_RESOURCE_STATE_RENDER_TARGET) {
			D3D12_RESOURCE_BARRIER transition{};
			transition.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			transition.Transition = { debugGameViewTexture_.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
				debugGameViewState_, D3D12_RESOURCE_STATE_RENDER_TARGET };
			commandList_->ResourceBarrier(1, &transition);
			debugGameViewState_ = D3D12_RESOURCE_STATE_RENDER_TARGET;
		}
#endif

		// 現在のバックバッファインデックス取得
		UINT backBufferIndex = swapChain_->GetCurrentBackBufferIndex();

		// Present → RenderTarget へ遷移
		barrier_.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		barrier_.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
		barrier_.Transition.pResource = swapChainResources_[backBufferIndex].Get();
		barrier_.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
		barrier_.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
		barrier_.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
		commandList_->ResourceBarrier(1, &barrier_);

		// 3Dの深度は輪郭線で参照するので保持する。前面UIは深度テストを使わない。
		D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = GetSceneOutputRTV();
		commandList_->OMSetRenderTargets(1, &rtvHandle, false, nullptr);

		// 画面クリア（お好みの色でOK）
		float clearColor[] = { 0.1f, 0.25f, 0.5f, 1.0f };
		commandList_->ClearRenderTargetView(rtvHandle, clearColor, 0, nullptr);
		// 深度のクリアは次フレームのPreDrawで行う。

		// ビューポート / シザー設定
		commandList_->RSSetViewports(1, &viewport_);
		commandList_->RSSetScissorRects(1, &scissorRect_);
	}

	D3D12_CPU_DESCRIPTOR_HANDLE DirectXCommon::GetSceneOutputRTV() const {
#if defined(_DEBUG) && defined(USE_IMGUI)
		if (debugGameViewTexture_) { return debugGameViewRtvHeap_->GetCPUDescriptorHandleForHeapStart(); }
#endif
		return rtvHandles_[swapChain_->GetCurrentBackBufferIndex()];
	}
#if defined(_DEBUG) && defined(USE_IMGUI)
	void DirectXCommon::InitializeDebugGameView() {
		debugGameViewTexture_ = CreateRenderTextureResource(device_, WindowsAPI::GetClientWidth(), WindowsAPI::GetClientHeight(),
			DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, { 0.1f, 0.25f, 0.5f, 1.0f });
		debugGameViewTexture_->SetName(L"Debug Game View (final composition)");
		debugGameViewRtvHeap_ = CreateDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1, false);
		device_->CreateRenderTargetView(debugGameViewTexture_.Get(), &rtvDesc_, debugGameViewRtvHeap_->GetCPUDescriptorHandleForHeapStart());
		debugGameViewState_ = D3D12_RESOURCE_STATE_RENDER_TARGET;
	}
	void DirectXCommon::EndDebugGameView() {
		D3D12_RESOURCE_BARRIER transition{};
		transition.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		transition.Transition = { debugGameViewTexture_.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
			D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE };
		commandList_->ResourceBarrier(1, &transition);
		debugGameViewState_ = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		const auto rtv = rtvHandles_[swapChain_->GetCurrentBackBufferIndex()];
		commandList_->OMSetRenderTargets(1, &rtv, false, nullptr);
		const float background[] = { 0.025f, 0.025f, 0.03f, 1.0f };
		commandList_->ClearRenderTargetView(rtv, background, 0, nullptr);
	}
	void DirectXCommon::ResizeDebugSwapchain(UINT width, UINT height) {
		if (width == 0 || height == 0) { return; }
		const auto desc = swapChainResources_[0]->GetDesc();
		if (desc.Width == width && desc.Height == height) { return; }
		// PostDrawで前フレームのGPU完了とコマンドリストのリセットを済ませている。
		for (auto& resource : swapChainResources_) { resource.Reset(); }
		DXGI_SWAP_CHAIN_DESC1 swapDesc{};
		HRESULT hr = swapChain_->GetDesc1(&swapDesc); assert(SUCCEEDED(hr));
		hr = swapChain_->ResizeBuffers(swapDesc.BufferCount, width, height, swapDesc.Format, swapDesc.Flags);
		assert(SUCCEEDED(hr));
		for (UINT i = 0; i < static_cast<UINT>(swapChainResources_.size()); ++i) {
			hr = swapChain_->GetBuffer(i, IID_PPV_ARGS(&swapChainResources_[i])); assert(SUCCEEDED(hr));
			device_->CreateRenderTargetView(swapChainResources_[i].Get(), &rtvDesc_, rtvHandles_[i]);
		}
		// ゲーム用のRenderTexture・深度・Viewportは1280x720のまま維持する。
	}
#endif

	void DirectXCommon::BeginDebugDraw() {
		const auto rtv = GetSceneOutputRTV();
		const auto dsv = dsvDescriptorHeap_->GetCPUDescriptorHandleForHeapStart();
		commandList_->OMSetRenderTargets(1, &rtv, false, &dsv);
	}

	void DirectXCommon::InitializeCopyImagePipeline() {
		if (copyImageInitialized_) { return; }

		// 1. シェーダコンパイル
		// パスは自分のフォルダ構成に合わせて調整
		Microsoft::WRL::ComPtr<IDxcBlob> vsBlob =
			CompileShader(L"resources/shaders/CopyImage.VS.hlsl", L"vs_6_0");
		Microsoft::WRL::ComPtr<IDxcBlob> psBlob =
			CompileShader(L"resources/shaders/CopyImage.PS.hlsl", L"ps_6_0");

		// 2. RootSignature 作成
		//   - t0: SRV (RenderTexture)
		//   - s0: Sampler
		CD3DX12_DESCRIPTOR_RANGE range{};
		range.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0); // t0, 1枚

		CD3DX12_ROOT_PARAMETER rootParam{};
		rootParam.InitAsDescriptorTable(1, &range, D3D12_SHADER_VISIBILITY_PIXEL);

		D3D12_STATIC_SAMPLER_DESC sampler{};
		sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
		sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
		sampler.MaxLOD = D3D12_FLOAT32_MAX;
		sampler.MinLOD = 0.0f;
		sampler.MipLODBias = 0.0f;
		sampler.MaxAnisotropy = 1;
		sampler.ShaderRegister = 0; // s0
		sampler.RegisterSpace = 0;
		sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

		CD3DX12_ROOT_SIGNATURE_DESC rsDesc{};
		rsDesc.Init(
			1, &rootParam,
			1, &sampler,
			D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT
		);

		Microsoft::WRL::ComPtr<ID3DBlob> rsBlob;
		Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
		HRESULT hr = D3D12SerializeRootSignature(
			&rsDesc,
			D3D_ROOT_SIGNATURE_VERSION_1,
			&rsBlob,
			&errorBlob
		);
		assert(SUCCEEDED(hr));

		hr = device_->CreateRootSignature(
			0,
			rsBlob->GetBufferPointer(),
			rsBlob->GetBufferSize(),
			IID_PPV_ARGS(&copyImageRootSignature_)
		);
		assert(SUCCEEDED(hr));

		// 3. PSO 作成
		D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
		psoDesc.pRootSignature = copyImageRootSignature_.Get();
		psoDesc.VS = { vsBlob->GetBufferPointer(), vsBlob->GetBufferSize() };
		psoDesc.PS = { psBlob->GetBufferPointer(), psBlob->GetBufferSize() };

		// フルスクリーン三角形なので InputLayout なし
		psoDesc.InputLayout = { nullptr, 0 };
		psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

		psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;

		// レンダーターゲット設定（Swapchain と同じ）
		psoDesc.NumRenderTargets = 1;
		psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		psoDesc.SampleDesc.Count = 1;

		// ブレンド / ラスタライザ / 深度ステンシル
		psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
		psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);

		// 深度は使わない（PDF18Pの DepthStencilState = false）
		D3D12_DEPTH_STENCIL_DESC dsDesc{};
		dsDesc.DepthEnable = FALSE;
		dsDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
		dsDesc.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
		dsDesc.StencilEnable = FALSE;
		psoDesc.DepthStencilState = dsDesc;
		psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

		hr = device_->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&copyImagePipelineState_));
		assert(SUCCEEDED(hr));

		copyImageInitialized_ = true;
	}

	void DirectXCommon::DrawRenderTextureToSwapchain() {

		assert(copyImageInitialized_ && "InitializeCopyImagePipeline を先に呼んでください");
		assert(renderTextureResource_ && "RenderTexture が作られていません");

		// 1. RenderTarget → PixelShaderResource へバリア
		{
			D3D12_RESOURCE_BARRIER barrier{};
			barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
			barrier.Transition.pResource = renderTextureResource_.Get();
			barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
			barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
			barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
			commandList_->ResourceBarrier(1, &barrier);
		}

		// 2. パイプライン / RootSignature 設定
		commandList_->SetGraphicsRootSignature(copyImageRootSignature_.Get());
		commandList_->SetPipelineState(copyImagePipelineState_.Get());
		commandList_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		// 3. SRV ヒープをセットし、t0 に RenderTexture の SRV をバインド
		if (srvManager_) {
			ID3D12DescriptorHeap* heaps[] = { srvManager_->GetSrvDescriptorHeap().Get() };
			commandList_->SetDescriptorHeaps(1, heaps);

			// RootParameter0 の DescriptorTable に renderTextureSrvIndex_ をセット
			srvManager_->SetGraphicsRootDescriptorTable(0, renderTextureSrvIndex_);
		}

		// 4. フルスクリーン三角形を描画 (頂点数3)
		commandList_->DrawInstanced(3, 1, 0, 0);

		// 5. PixelShaderResource → RenderTarget に戻す
		{
			D3D12_RESOURCE_BARRIER barrier{};
			barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
			barrier.Transition.pResource = renderTextureResource_.Get();
			barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
			barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
			barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
			commandList_->ResourceBarrier(1, &barrier);
		}
	}

	void DirectXCommon::InitializeRadialBlurPipeline() {
		if (radialBlurInitialized_) { return; }

		// t0 に画面、b0 にそのフレームのブラー強度を渡す。
		CD3DX12_DESCRIPTOR_RANGE range{};
		range.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);
		CD3DX12_ROOT_PARAMETER rootParams[2]{};
		rootParams[0].InitAsDescriptorTable(1, &range, D3D12_SHADER_VISIBILITY_PIXEL);
		rootParams[1].InitAsConstants(1, 0, 0, D3D12_SHADER_VISIBILITY_PIXEL);
		const CD3DX12_STATIC_SAMPLER_DESC sampler(
			0, D3D12_FILTER_MIN_MAG_MIP_LINEAR,
			D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
			D3D12_TEXTURE_ADDRESS_MODE_CLAMP);
		const CD3DX12_ROOT_SIGNATURE_DESC rsDesc(2, rootParams, 1, &sampler);
		Microsoft::WRL::ComPtr<ID3DBlob> rootBlob;
		HRESULT hr = D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &rootBlob, nullptr);
		assert(SUCCEEDED(hr));
		hr = device_->CreateRootSignature(0, rootBlob->GetBufferPointer(), rootBlob->GetBufferSize(),
			IID_PPV_ARGS(&radialBlurRootSignature_));
		assert(SUCCEEDED(hr));

		// VS は CopyImage と同じフルスクリーントライアングル
		Microsoft::WRL::ComPtr<IDxcBlob> vsBlob =
			CompileShader(L"resources/shaders/CopyImage.VS.hlsl", L"vs_6_0");
		// PS だけ RadialBlur
		Microsoft::WRL::ComPtr<IDxcBlob> psBlob =
			CompileShader(L"resources/shaders/RadialBlur.PS.hlsl", L"ps_6_0");

		D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
		psoDesc.pRootSignature = radialBlurRootSignature_.Get();
		psoDesc.VS = { vsBlob->GetBufferPointer(), vsBlob->GetBufferSize() };
		psoDesc.PS = { psBlob->GetBufferPointer(), psBlob->GetBufferSize() };

		// フルスクリーン三角形なので InputLayout なし
		psoDesc.InputLayout = { nullptr, 0 };
		psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

		psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;

		// レンダーターゲット設定（Swapchain と同じ）
		psoDesc.NumRenderTargets = 1;
		psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		psoDesc.SampleDesc.Count = 1;

		// ブレンド / ラスタライザ / 深度ステンシル
		psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
		psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);

		// 深度は使わない
		D3D12_DEPTH_STENCIL_DESC dsDesc{};
		dsDesc.DepthEnable = FALSE;
		dsDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
		dsDesc.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
		dsDesc.StencilEnable = FALSE;
		psoDesc.DepthStencilState = dsDesc;
		psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

		hr = device_->CreateGraphicsPipelineState(
			&psoDesc, IID_PPV_ARGS(&radialBlurPipelineState_));
		assert(SUCCEEDED(hr));

		radialBlurInitialized_ = true;
	}

	void DirectXCommon::ApplyRadialBlur(
		ID3D12Resource* inputTex,
		uint32_t        inputSrvIndex,
		ID3D12Resource* outputTex,
		D3D12_CPU_DESCRIPTOR_HANDLE outputRtv) {

		if (!radialBlurInitialized_ || !inputTex || !outputTex) {
			return;
		}

		// ===== 1. 入力テクスチャだけ RT → PS にする =====
		D3D12_RESOURCE_BARRIER barrier{};
		barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
		barrier.Transition.pResource = inputTex;
		barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
		barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
		barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		commandList_->ResourceBarrier(1, &barrier);

		// ===== 2. 出力RTVセット & 描画 =====
		commandList_->OMSetRenderTargets(1, &outputRtv, false, nullptr);

		commandList_->SetGraphicsRootSignature(radialBlurRootSignature_.Get());
		commandList_->SetPipelineState(radialBlurPipelineState_.Get());
		commandList_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		if (srvManager_) {
			ID3D12DescriptorHeap* heaps[] = { srvManager_->GetSrvDescriptorHeap().Get() };
			commandList_->SetDescriptorHeaps(1, heaps);
			srvManager_->SetGraphicsRootDescriptorTable(0, inputSrvIndex);
		}

		// エディターのプレビューは従来と同じ強度で描く。
		const float strength = postEffectPreview_ == PostEffectPreview::Game && radialBlurEffect_
			? radialBlurEffect_->GetStrength() : 1.0f;
		commandList_->SetGraphicsRoot32BitConstants(1, 1, &strength, 0);
		commandList_->DrawInstanced(3, 1, 0, 0);

		// ===== 3. 入力テクスチャだけ PS → RT に戻す =====
		barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
		commandList_->ResourceBarrier(1, &barrier);
	}

	void DirectXCommon::InitializeVignettingPipeline() {
		if (vignettingInitialized_) { return; }

		// VS は CopyImage と共通
		Microsoft::WRL::ComPtr<IDxcBlob> vsBlob =
			CompileShader(L"resources/shaders/CopyImage.VS.hlsl", L"vs_6_0");
		// PS は Vignetting 専用
		Microsoft::WRL::ComPtr<IDxcBlob> psBlob =
			CompileShader(L"resources/shaders/Vignetting.PS.hlsl", L"ps_6_0");

		// RootSignature
		CD3DX12_DESCRIPTOR_RANGE range{};
		range.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0); // t0

		CD3DX12_ROOT_PARAMETER rootParams[2];
		// 0: SRV テーブル (t0)
		rootParams[0].InitAsDescriptorTable(1, &range, D3D12_SHADER_VISIBILITY_PIXEL);
		// 1: 定数バッファ (b0)
		rootParams[1].InitAsConstantBufferView(0, 0, D3D12_SHADER_VISIBILITY_PIXEL);

		D3D12_STATIC_SAMPLER_DESC sampler{};
		sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
		sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
		sampler.MaxLOD = D3D12_FLOAT32_MAX;
		sampler.MinLOD = 0.0f;
		sampler.MipLODBias = 0.0f;
		sampler.MaxAnisotropy = 1;
		sampler.ShaderRegister = 0; // s0
		sampler.RegisterSpace = 0;
		sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

		CD3DX12_ROOT_SIGNATURE_DESC rsDesc{};
		rsDesc.Init(
			_countof(rootParams), rootParams,
			1, &sampler,
			D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT
		);

		Microsoft::WRL::ComPtr<ID3DBlob> rsBlob;
		Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
		HRESULT hr = D3D12SerializeRootSignature(
			&rsDesc,
			D3D_ROOT_SIGNATURE_VERSION_1,
			&rsBlob,
			&errorBlob
		);
		assert(SUCCEEDED(hr));

		hr = device_->CreateRootSignature(
			0,
			rsBlob->GetBufferPointer(),
			rsBlob->GetBufferSize(),
			IID_PPV_ARGS(&vignettingRootSignature_)
		);
		assert(SUCCEEDED(hr));

		// PSO
		D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
		psoDesc.pRootSignature = vignettingRootSignature_.Get();
		psoDesc.VS = { vsBlob->GetBufferPointer(), vsBlob->GetBufferSize() };
		psoDesc.PS = { psBlob->GetBufferPointer(), psBlob->GetBufferSize() };

		psoDesc.InputLayout = { nullptr, 0 };
		psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
		psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
		psoDesc.NumRenderTargets = 1;
		psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		psoDesc.SampleDesc.Count = 1;
		psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
		psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);

		D3D12_DEPTH_STENCIL_DESC dsDesc{};
		dsDesc.DepthEnable = FALSE;
		dsDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
		dsDesc.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
		dsDesc.StencilEnable = FALSE;
		psoDesc.DepthStencilState = dsDesc;
		psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

		hr = device_->CreateGraphicsPipelineState(
			&psoDesc, IID_PPV_ARGS(&vignettingPipelineState_));
		assert(SUCCEEDED(hr));

		// 定数バッファ作成＆マップ
		vignettingConstantBuffer_ = CreateBufferResource(sizeof(VignettingCB));
		vignettingConstantBuffer_->Map(
			0, nullptr, &vignettingMappedData_);

		// 初期値
		auto* cb = reinterpret_cast<VignettingCB*>(vignettingMappedData_);
		cb->color = { 0.0f, 0.0f, 0.0f, 1.0f }; // 黒縁
		cb->intensity = 0.8f;
		cb->radius = 0.6f;
		cb->softness = 0.4f;
		cb->padding = 0.0f;

		vignettingInitialized_ = true;
	}

	void DirectXCommon::ApplyVignetting(
		ID3D12Resource* inputTex,
		uint32_t        inputSrvIndex,
		ID3D12Resource* outputTex,
		D3D12_CPU_DESCRIPTOR_HANDLE outputRtv) {

		if (!vignettingInitialized_ || !inputTex) {
			return;
		}

		// 入力テクスチャを PixelShaderResource へ
		{
			D3D12_RESOURCE_BARRIER barrier{};
			barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
			barrier.Transition.pResource = inputTex;
			barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
			barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
			barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
			commandList_->ResourceBarrier(1, &barrier);
		}

		// 出力RTVセット
		commandList_->OMSetRenderTargets(1, &outputRtv, false, nullptr);

		// パイプライン設定
		commandList_->SetGraphicsRootSignature(vignettingRootSignature_.Get());
		commandList_->SetPipelineState(vignettingPipelineState_.Get());
		commandList_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		// SRV ヒープ + t0
		if (srvManager_) {
			ID3D12DescriptorHeap* heaps[] = { srvManager_->GetSrvDescriptorHeap().Get() };
			commandList_->SetDescriptorHeaps(1, heaps);
			srvManager_->SetGraphicsRootDescriptorTable(0, inputSrvIndex);
		}

		// b0: 定数バッファ
		if (vignettingConstantBuffer_) {
			commandList_->SetGraphicsRootConstantBufferView(
				1, vignettingConstantBuffer_->GetGPUVirtualAddress());
		}

		// フルスクリーントライアングル
		commandList_->DrawInstanced(3, 1, 0, 0);

		// 入力テクスチャを RenderTarget 戻し
		{
			D3D12_RESOURCE_BARRIER barrier{};
			barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
			barrier.Transition.pResource = inputTex;
			barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
			barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
			barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
			commandList_->ResourceBarrier(1, &barrier);
		}
	}

	void DirectXCommon::InitializeWaterRipplePipeline() {
		if (rippleInitialized_) { return; }

		// VS は CopyImage と共通
		Microsoft::WRL::ComPtr<IDxcBlob> vsBlob =
			CompileShader(L"resources/shaders/CopyImage.VS.hlsl", L"vs_6_0");
		// PS は WaterRipple 専用
		Microsoft::WRL::ComPtr<IDxcBlob> psBlob =
			CompileShader(L"resources/shaders/Ripple.PS.hlsl", L"ps_6_0");

		// RootSignature（Vignetting とほぼ同じ構成：t0 + b0 + s0）
		CD3DX12_DESCRIPTOR_RANGE range{};
		range.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0); // t0

		CD3DX12_ROOT_PARAMETER rootParams[2];
		// 0: SRV テーブル (t0)
		rootParams[0].InitAsDescriptorTable(1, &range, D3D12_SHADER_VISIBILITY_PIXEL);
		// 1: 定数バッファ (b0)
		rootParams[1].InitAsConstantBufferView(0, 0, D3D12_SHADER_VISIBILITY_PIXEL);

		D3D12_STATIC_SAMPLER_DESC sampler{};
		sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
		sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
		sampler.MaxLOD = D3D12_FLOAT32_MAX;
		sampler.MinLOD = 0.0f;
		sampler.MipLODBias = 0.0f;
		sampler.MaxAnisotropy = 1;
		sampler.ShaderRegister = 0; // s0
		sampler.RegisterSpace = 0;
		sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

		CD3DX12_ROOT_SIGNATURE_DESC rsDesc{};
		rsDesc.Init(
			_countof(rootParams), rootParams,
			1, &sampler,
			D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT
		);

		Microsoft::WRL::ComPtr<ID3DBlob> rsBlob;
		Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
		HRESULT hr = D3D12SerializeRootSignature(
			&rsDesc,
			D3D_ROOT_SIGNATURE_VERSION_1,
			&rsBlob,
			&errorBlob
		);
		assert(SUCCEEDED(hr));

		hr = device_->CreateRootSignature(
			0,
			rsBlob->GetBufferPointer(),
			rsBlob->GetBufferSize(),
			IID_PPV_ARGS(&rippleRootSignature_)
		);
		assert(SUCCEEDED(hr));

		// PSO
		D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
		psoDesc.pRootSignature = rippleRootSignature_.Get();
		psoDesc.VS = { vsBlob->GetBufferPointer(), vsBlob->GetBufferSize() };
		psoDesc.PS = { psBlob->GetBufferPointer(), psBlob->GetBufferSize() };

		psoDesc.InputLayout = { nullptr, 0 };
		psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
		psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
		psoDesc.NumRenderTargets = 1;
		psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		psoDesc.SampleDesc.Count = 1;
		psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
		psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);

		D3D12_DEPTH_STENCIL_DESC dsDesc{};
		dsDesc.DepthEnable = FALSE;
		dsDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
		dsDesc.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
		dsDesc.StencilEnable = FALSE;
		psoDesc.DepthStencilState = dsDesc;
		psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

		hr = device_->CreateGraphicsPipelineState(
			&psoDesc, IID_PPV_ARGS(&ripplePipelineState_));
		assert(SUCCEEDED(hr));

		// 定数バッファ作成＆マップ
		rippleConstantBuffer_ = CreateBufferResource(sizeof(WaterRippleCB));
		rippleConstantBuffer_->Map(0, nullptr, &rippleMappedData_);

		// 初期値
		auto* cb = reinterpret_cast<WaterRippleCB*>(rippleMappedData_);
		cb->center = { 0.5f, 0.5f };
		cb->radius = 0.0f;
		cb->amplitude = 0.0f;
		cb->frequency = 40.0f;
		cb->width = 40.0f;
		cb->color = { 1.0f, 1.0f, 1.0f }; // デフォルト白
		cb->colorIntensity = 0.0f;        // 初期は色なし

		rippleInitialized_ = true;
	}

	void DirectXCommon::InitializeFogPipeline() {
		if (fogInitialized_) { return; }

		// VS は CopyImage と共通
		Microsoft::WRL::ComPtr<IDxcBlob> vsBlob =
			CompileShader(L"resources/shaders/CopyImage.VS.hlsl", L"vs_6_0");
		// PS は Fog 専用
		Microsoft::WRL::ComPtr<IDxcBlob> psBlob =
			CompileShader(L"resources/shaders/Fog.PS.hlsl", L"ps_6_0");

		// RootSignature（Vignetting / Ripple と同じ：t0 + b0 + s0）
		CD3DX12_DESCRIPTOR_RANGE range{};
		range.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0); // t0

		CD3DX12_ROOT_PARAMETER rootParams[2];
		// 0: SRV テーブル (t0)
		rootParams[0].InitAsDescriptorTable(1, &range, D3D12_SHADER_VISIBILITY_PIXEL);
		// 1: 定数バッファ (b0)
		rootParams[1].InitAsConstantBufferView(0, 0, D3D12_SHADER_VISIBILITY_PIXEL);

		D3D12_STATIC_SAMPLER_DESC sampler{};
		sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
		sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
		sampler.MaxLOD = D3D12_FLOAT32_MAX;
		sampler.MinLOD = 0.0f;
		sampler.MipLODBias = 0.0f;
		sampler.MaxAnisotropy = 1;
		sampler.ShaderRegister = 0; // s0
		sampler.RegisterSpace = 0;
		sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

		CD3DX12_ROOT_SIGNATURE_DESC rsDesc{};
		rsDesc.Init(
			_countof(rootParams), rootParams,
			1, &sampler,
			D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT
		);

		Microsoft::WRL::ComPtr<ID3DBlob> rsBlob;
		Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
		HRESULT hr = D3D12SerializeRootSignature(
			&rsDesc,
			D3D_ROOT_SIGNATURE_VERSION_1,
			&rsBlob,
			&errorBlob
		);
		assert(SUCCEEDED(hr));

		hr = device_->CreateRootSignature(
			0,
			rsBlob->GetBufferPointer(),
			rsBlob->GetBufferSize(),
			IID_PPV_ARGS(&fogRootSignature_)
		);
		assert(SUCCEEDED(hr));

		// PSO
		D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
		psoDesc.pRootSignature = fogRootSignature_.Get();
		psoDesc.VS = { vsBlob->GetBufferPointer(), vsBlob->GetBufferSize() };
		psoDesc.PS = { psBlob->GetBufferPointer(), psBlob->GetBufferSize() };

		psoDesc.InputLayout = { nullptr, 0 };
		psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
		psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
		psoDesc.NumRenderTargets = 1;
		psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		psoDesc.SampleDesc.Count = 1;
		psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
		psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);

		D3D12_DEPTH_STENCIL_DESC dsDesc{};
		dsDesc.DepthEnable = FALSE;
		dsDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
		dsDesc.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
		dsDesc.StencilEnable = FALSE;
		psoDesc.DepthStencilState = dsDesc;
		psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

		hr = device_->CreateGraphicsPipelineState(
			&psoDesc, IID_PPV_ARGS(&fogPipelineState_));
		assert(SUCCEEDED(hr));

		// 定数バッファ作成＆マップ
		fogConstantBuffer_ = CreateBufferResource(sizeof(FogCB));
		fogConstantBuffer_->Map(0, nullptr, &fogMappedData_);

		// 初期値
		auto* cb = reinterpret_cast<FogCB*>(fogMappedData_);
		cb->FogColor = { 0.9f, 0.9f, 1.0f };
		cb->FogDensity = 1.0f;
		cb->FogStart = 0.0f;
		cb->FogEnd = 1.0f;
		cb->NoiseScale = 4.0f;
		cb->NoiseStrength = 0.0f;
		cb->Time = 0.0f;
		cb->worldScale = 0.02f;                 // とりあえず適当な値
		cb->worldPos = { 0.0f, 0.0f, 0.0f };
		cb->padding2 = 0.0f;

		fogInitialized_ = true;
	}

	void DirectXCommon::InitializeAuraPipeline() {
		if (auraInitialized_) { return; }

		// VS は CopyImage と共通
		Microsoft::WRL::ComPtr<IDxcBlob> vsBlob =
			CompileShader(L"resources/shaders/CopyImage.VS.hlsl", L"vs_6_0");
		Microsoft::WRL::ComPtr<IDxcBlob> psBlob =
			CompileShader(L"resources/shaders/Aura.PS.hlsl", L"ps_6_0");

		// RootSignature（t0 + b0 + sampler）
		CD3DX12_DESCRIPTOR_RANGE range{};
		range.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0); // t0

		CD3DX12_ROOT_PARAMETER rootParams[2];
		rootParams[0].InitAsDescriptorTable(1, &range, D3D12_SHADER_VISIBILITY_PIXEL); // SRV
		rootParams[1].InitAsConstantBufferView(0, 0, D3D12_SHADER_VISIBILITY_PIXEL);  // b0

		D3D12_STATIC_SAMPLER_DESC sampler{};
		sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
		sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
		sampler.MaxLOD = D3D12_FLOAT32_MAX;
		sampler.ShaderRegister = 0; // s0
		sampler.RegisterSpace = 0;
		sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

		CD3DX12_ROOT_SIGNATURE_DESC rsDesc{};
		rsDesc.Init(
			_countof(rootParams), rootParams,
			1, &sampler,
			D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT
		);

		Microsoft::WRL::ComPtr<ID3DBlob> rsBlob;
		Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
		HRESULT hr = D3D12SerializeRootSignature(
			&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &rsBlob, &errorBlob);
		assert(SUCCEEDED(hr));

		hr = device_->CreateRootSignature(
			0, rsBlob->GetBufferPointer(), rsBlob->GetBufferSize(),
			IID_PPV_ARGS(&auraRootSignature_));
		assert(SUCCEEDED(hr));

		// PSO
		D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
		psoDesc.pRootSignature = auraRootSignature_.Get();
		psoDesc.VS = { vsBlob->GetBufferPointer(), vsBlob->GetBufferSize() };
		psoDesc.PS = { psBlob->GetBufferPointer(), psBlob->GetBufferSize() };
		psoDesc.InputLayout = { nullptr, 0 };
		psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
		psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
		psoDesc.NumRenderTargets = 1;
		psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		psoDesc.SampleDesc.Count = 1;
		psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
		psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);

		D3D12_DEPTH_STENCIL_DESC dsDesc{};
		dsDesc.DepthEnable = FALSE;
		dsDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
		dsDesc.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
		dsDesc.StencilEnable = FALSE;
		psoDesc.DepthStencilState = dsDesc;
		psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

		hr = device_->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&auraPipelineState_));
		assert(SUCCEEDED(hr));

		// 定数バッファ
		auraConstantBuffer_ = CreateBufferResource(sizeof(AuraCB));
		auraConstantBuffer_->Map(0, nullptr, &auraMappedData_);

		auto* cb = reinterpret_cast<AuraCB*>(auraMappedData_);
		cb->CenterUV = { 0.5f, 0.5f };
		cb->TopUV = { 0.5f, 0.35f };
		cb->BottomUV = { 0.5f, 0.70f };
		cb->Aspect = WindowsAPI::GetClientWidth() / (float)WindowsAPI::GetClientHeight();
		cb->Time = 0.0f;
		cb->Radius = 0.22f;
		cb->Intensity = 0.0f;
		cb->UseRing = 1.0f;
		cb->RingRadius = 0.12f;
		cb->RingWidth = 22.0f;
		cb->ColorA = { 0.2f, 0.6f, 1.0f };
		cb->_pad0 = 0.0f;
		cb->ColorB = { 1.0f, 0.85f, 0.2f };
		cb->Mix = 0.25f;
		// 立体っぽい揺れ用
		cb->Taper = 0.65f;
		cb->NoiseScale = 7.0f;
		cb->NoiseSpeed = 1.4f;
		cb->FlameStrength = 1.4f;
		cb->EdgePower = 2.2f;
		cb->VerticalFade = 0.12f;

		auraInitialized_ = true;
	}

	void DirectXCommon::InitializeAuraVolumePipeline() {
		if (auraVolumeInitialized_) { return; }

		// シェーダ
		Microsoft::WRL::ComPtr<IDxcBlob> vsBlob =
			CompileShader(L"resources/shaders/AuraVolume.VS.hlsl", L"vs_6_0");
		Microsoft::WRL::ComPtr<IDxcBlob> psBlob =
			CompileShader(L"resources/shaders/AuraVolume.PS.hlsl", L"ps_6_0");

		// RootSignature: b0 だけ（VS/PS共通）
		CD3DX12_ROOT_PARAMETER rootParams[1];
		rootParams[0].InitAsConstantBufferView(0, 0, D3D12_SHADER_VISIBILITY_ALL);

		CD3DX12_ROOT_SIGNATURE_DESC rsDesc{};
		rsDesc.Init(
			1, rootParams,
			0, nullptr,
			D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT
		);

		Microsoft::WRL::ComPtr<ID3DBlob> rsBlob;
		Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
		HRESULT hr = D3D12SerializeRootSignature(
			&rsDesc,
			D3D_ROOT_SIGNATURE_VERSION_1,
			&rsBlob,
			&errorBlob
		);
		assert(SUCCEEDED(hr));

		hr = device_->CreateRootSignature(
			0,
			rsBlob->GetBufferPointer(),
			rsBlob->GetBufferSize(),
			IID_PPV_ARGS(&auraVolumeRootSignature_)
		);
		assert(SUCCEEDED(hr));

		// InputLayout（Quad）
		D3D12_INPUT_ELEMENT_DESC inputLayout[] = {
			{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,
			  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12,
			  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		};

		// PSO
		D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
		psoDesc.pRootSignature = auraVolumeRootSignature_.Get();
		psoDesc.VS = { vsBlob->GetBufferPointer(), vsBlob->GetBufferSize() };
		psoDesc.PS = { psBlob->GetBufferPointer(), psBlob->GetBufferSize() };

		psoDesc.InputLayout = { inputLayout, _countof(inputLayout) };
		psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

		psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
		psoDesc.NumRenderTargets = 1;
		psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB; // RenderTextureと合わせ
		psoDesc.SampleDesc.Count = 1;

		// Rasterizer
		psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
		psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; // 両面でOK

		// Depth: ZTest ON / ZWrite OFF
		D3D12_DEPTH_STENCIL_DESC dsDesc{};
		dsDesc.DepthEnable = TRUE;
		dsDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
		dsDesc.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
		dsDesc.StencilEnable = FALSE;
		psoDesc.DepthStencilState = dsDesc;
		psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

		// Blend: 加算（ONE + ONE）
		D3D12_BLEND_DESC blendDesc = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
		blendDesc.RenderTarget[0].BlendEnable = TRUE;
		blendDesc.RenderTarget[0].SrcBlend = D3D12_BLEND_ONE;
		blendDesc.RenderTarget[0].DestBlend = D3D12_BLEND_ONE;
		blendDesc.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
		blendDesc.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
		blendDesc.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_ONE;
		blendDesc.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
		blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
		psoDesc.BlendState = blendDesc;

		hr = device_->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&auraVolumePipelineState_));
		assert(SUCCEEDED(hr));

		// 定数バッファ作成&マップ
		auraVolumeConstantBuffer_ = CreateBufferResource(sizeof(AuraVolumeCB));
		auraVolumeConstantBuffer_->Map(0, nullptr, &auraVolumeMappedData_);

		// 頂点バッファ（Quad 6頂点）
		struct Vtx { float px, py, pz; float u, v; };
		Vtx v[6] = {
			{-1, 0, 0, 0, 1},
			{-1, 1, 0, 0, 0},
			{ 1, 1, 0, 1, 0},

			{-1, 0, 0, 0, 1},
			{ 1, 1, 0, 1, 0},
			{ 1, 0, 0, 1, 1},
		};

		auraVolumeVB_ = CreateBufferResource(sizeof(v));
		void* mapped = nullptr;
		auraVolumeVB_->Map(0, nullptr, &mapped);
		memcpy(mapped, v, sizeof(v));
		auraVolumeVB_->Unmap(0, nullptr);

		auraVolumeVBView_.BufferLocation = auraVolumeVB_->GetGPUVirtualAddress();
		auraVolumeVBView_.SizeInBytes = (UINT)sizeof(v);
		auraVolumeVBView_.StrideInBytes = sizeof(Vtx);

		auraVolumeInitialized_ = true;
	}

	void DirectXCommon::InitializeFogVolumePipeline() {
		if (fogVolumeInitialized_) { return; }

		// シェーダ
		Microsoft::WRL::ComPtr<IDxcBlob> vsBlob =
			CompileShader(L"resources/shaders/FogVolume.VS.hlsl", L"vs_6_0");
		Microsoft::WRL::ComPtr<IDxcBlob> psBlob =
			CompileShader(L"resources/shaders/FogVolume.PS.hlsl", L"ps_6_0");

		// RootSignature: b0 のみ
		CD3DX12_ROOT_PARAMETER rootParams[1];
		rootParams[0].InitAsConstantBufferView(0, 0, D3D12_SHADER_VISIBILITY_ALL);

		CD3DX12_ROOT_SIGNATURE_DESC rsDesc{};
		rsDesc.Init(
			1, rootParams,
			0, nullptr,
			D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT
		);

		Microsoft::WRL::ComPtr<ID3DBlob> rsBlob;
		Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
		HRESULT hr = D3D12SerializeRootSignature(
			&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &rsBlob, &errorBlob
		);
		assert(SUCCEEDED(hr));

		hr = device_->CreateRootSignature(
			0, rsBlob->GetBufferPointer(), rsBlob->GetBufferSize(),
			IID_PPV_ARGS(&fogVolumeRootSignature_)
		);
		assert(SUCCEEDED(hr));

		// InputLayout（Quad）
		D3D12_INPUT_ELEMENT_DESC inputLayout[] = {
			{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,
			  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12,
			  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		};

		// PSO
		D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
		psoDesc.pRootSignature = fogVolumeRootSignature_.Get();
		psoDesc.VS = { vsBlob->GetBufferPointer(), vsBlob->GetBufferSize() };
		psoDesc.PS = { psBlob->GetBufferPointer(), psBlob->GetBufferSize() };

		psoDesc.InputLayout = { inputLayout, _countof(inputLayout) };
		psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

		psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
		psoDesc.NumRenderTargets = 1;
		psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		psoDesc.SampleDesc.Count = 1;

		// Rasterizer
		psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
		psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;

		// Depth: ZTest ON / ZWrite OFF
		D3D12_DEPTH_STENCIL_DESC dsDesc{};
		dsDesc.DepthEnable = TRUE;
		dsDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
		dsDesc.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
		dsDesc.StencilEnable = FALSE;
		psoDesc.DepthStencilState = dsDesc;
		psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

		// Blend: αブレンド（霧）
		D3D12_BLEND_DESC blendDesc = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
		blendDesc.RenderTarget[0].BlendEnable = TRUE;
		blendDesc.RenderTarget[0].SrcBlend = D3D12_BLEND_SRC_ALPHA;
		blendDesc.RenderTarget[0].DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
		blendDesc.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
		blendDesc.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
		blendDesc.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
		blendDesc.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
		blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
		psoDesc.BlendState = blendDesc;

		hr = device_->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&fogVolumePipelineState_));
		assert(SUCCEEDED(hr));

		// 定数バッファ
		fogVolumeConstantBuffer_ = CreateBufferResource(sizeof(FogVolumeCB));
		fogVolumeConstantBuffer_->Map(0, nullptr, &fogVolumeMappedData_);

		// 頂点バッファ（Quad 6頂点 / XY は [-1..1]）
		struct Vtx { float px, py, pz; float u, v; };
		Vtx v[6] = {
			{-1, -1, 0, 0, 1},
			{-1,  1, 0, 0, 0},
			{ 1,  1, 0, 1, 0},

			{-1, -1, 0, 0, 1},
			{ 1,  1, 0, 1, 0},
			{ 1, -1, 0, 1, 1},
		};

		fogVolumeVB_ = CreateBufferResource(sizeof(v));
		void* mapped = nullptr;
		fogVolumeVB_->Map(0, nullptr, &mapped);
		memcpy(mapped, v, sizeof(v));
		fogVolumeVB_->Unmap(0, nullptr);

		fogVolumeVBView_.BufferLocation = fogVolumeVB_->GetGPUVirtualAddress();
		fogVolumeVBView_.SizeInBytes = (UINT)sizeof(v);
		fogVolumeVBView_.StrideInBytes = sizeof(Vtx);

		fogVolumeInitialized_ = true;
	}

	void DirectXCommon::InitializeSmokeVolumePipeline() {
		if (smokeVolumeInitialized_) { return; }

		// シェーダ
		Microsoft::WRL::ComPtr<IDxcBlob> vsBlob =
			CompileShader(L"resources/shaders/SmokeVolume.VS.hlsl", L"vs_6_0");
		Microsoft::WRL::ComPtr<IDxcBlob> psBlob =
			CompileShader(L"resources/shaders/SmokeVolume.PS.hlsl", L"ps_6_0");

		// RootSignature: b0 のみ
		CD3DX12_ROOT_PARAMETER rootParams[1];
		rootParams[0].InitAsConstantBufferView(0, 0, D3D12_SHADER_VISIBILITY_ALL);

		CD3DX12_ROOT_SIGNATURE_DESC rsDesc;
		rsDesc.Init(_countof(rootParams), rootParams, 0, nullptr,
			D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

		Microsoft::WRL::ComPtr<ID3DBlob> signatureBlob;
		Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
		HRESULT hr = D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1,
			signatureBlob.GetAddressOf(), errorBlob.GetAddressOf());
		assert(SUCCEEDED(hr));

		hr = device_->CreateRootSignature(0, signatureBlob->GetBufferPointer(),
			signatureBlob->GetBufferSize(), IID_PPV_ARGS(smokeVolumeRootSignature_.GetAddressOf()));
		assert(SUCCEEDED(hr));

		// InputLayout（Fogと同じ）
		D3D12_INPUT_ELEMENT_DESC inputLayout[] = {
			{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
			{"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
		};

		D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
		psoDesc.pRootSignature = smokeVolumeRootSignature_.Get();
		psoDesc.VS = { vsBlob->GetBufferPointer(), vsBlob->GetBufferSize() };
		psoDesc.PS = { psBlob->GetBufferPointer(), psBlob->GetBufferSize() };
		psoDesc.InputLayout = { inputLayout, _countof(inputLayout) };

		psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
		psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;

		psoDesc.NumRenderTargets = 1;
		psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		psoDesc.SampleDesc.Count = 1;

		// Rasterizer
		psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
		psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;

		// Depth: ZTest ON / ZWrite OFF
		D3D12_DEPTH_STENCIL_DESC dsDesc{};
		dsDesc.DepthEnable = TRUE;
		dsDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
		dsDesc.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
		dsDesc.StencilEnable = FALSE;
		psoDesc.DepthStencilState = dsDesc;
		psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

		// Blend: αブレンド（Fogと同じ）
		D3D12_BLEND_DESC blendDesc = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
		blendDesc.RenderTarget[0].BlendEnable = TRUE;
		blendDesc.RenderTarget[0].SrcBlend = D3D12_BLEND_SRC_ALPHA;
		blendDesc.RenderTarget[0].DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
		blendDesc.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
		blendDesc.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
		blendDesc.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
		blendDesc.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
		blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
		psoDesc.BlendState = blendDesc;

		hr = device_->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(smokeVolumePipelineState_.GetAddressOf()));
		assert(SUCCEEDED(hr));

		// ===== クアッドVB（FogのコピペでOK）=====
		struct Vtx { Vector3 pos; Vector2 uv; };
		Vtx v[6] = {
			{{-1, -1, 0}, {0,1}}, {{-1,  1, 0}, {0,0}}, {{ 1,  1, 0}, {1,0}},
			{{-1, -1, 0}, {0,1}}, {{ 1,  1, 0}, {1,0}}, {{ 1, -1, 0}, {1,1}},
		};

		smokeVolumeVertexBuffer_ = CreateBufferResource(sizeof(v));
		void* mapped = nullptr;
		smokeVolumeVertexBuffer_->Map(0, nullptr, &mapped);
		memcpy(mapped, v, sizeof(v));
		smokeVolumeVertexBuffer_->Unmap(0, nullptr);

		smokeVolumeVBView_.BufferLocation = smokeVolumeVertexBuffer_->GetGPUVirtualAddress();
		smokeVolumeVBView_.SizeInBytes = (UINT)sizeof(v);
		smokeVolumeVBView_.StrideInBytes = sizeof(Vtx);

		// ===== 定数バッファ =====
		smokeVolumeConstantBuffer_ = CreateBufferResource(sizeof(SmokeVolumeCB));
		smokeVolumeConstantBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&smokeVolumeCB_));

		smokeVolumeInitialized_ = true;
	}

	void TKM::DirectXCommon::InitializeLaserBeamPipeline() {
		if (laserBeamInitialized_) { return; }

		Microsoft::WRL::ComPtr<IDxcBlob> vsBlob =
			CompileShader(L"resources/shaders/LaserBeam.VS.hlsl", L"vs_6_0");
		Microsoft::WRL::ComPtr<IDxcBlob> psBlob =
			CompileShader(L"resources/shaders/LaserBeam.PS.hlsl", L"ps_6_0");

		// RootSignature: b0 only
		CD3DX12_ROOT_PARAMETER rootParams[1];
		rootParams[0].InitAsConstantBufferView(0, 0, D3D12_SHADER_VISIBILITY_ALL);

		CD3DX12_ROOT_SIGNATURE_DESC rsDesc{};
		rsDesc.Init(1, rootParams, 0, nullptr,
			D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

		Microsoft::WRL::ComPtr<ID3DBlob> rsBlob;
		Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
		HRESULT hr = D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &rsBlob, &errorBlob);
		assert(SUCCEEDED(hr));

		hr = device_->CreateRootSignature(
			0, rsBlob->GetBufferPointer(), rsBlob->GetBufferSize(),
			IID_PPV_ARGS(&laserBeamRootSignature_));
		assert(SUCCEEDED(hr));

		// InputLayout（Quad）
		D3D12_INPUT_ELEMENT_DESC inputLayout[] = {
			{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,
			  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12,
			  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		};

		D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
		psoDesc.pRootSignature = laserBeamRootSignature_.Get();
		psoDesc.VS = { vsBlob->GetBufferPointer(), vsBlob->GetBufferSize() };
		psoDesc.PS = { psBlob->GetBufferPointer(), psBlob->GetBufferSize() };

		psoDesc.InputLayout = { inputLayout, _countof(inputLayout) };
		psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

		psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
		psoDesc.NumRenderTargets = 1;
		psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		psoDesc.SampleDesc.Count = 1;

		// Rasterizer
		psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
		psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;

		// Depth: ZTest ON / ZWrite OFF（空間上の光なのでZで馴染ませる）
		D3D12_DEPTH_STENCIL_DESC dsDesc{};
		dsDesc.DepthEnable = TRUE;
		dsDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
		dsDesc.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
		dsDesc.StencilEnable = FALSE;
		psoDesc.DepthStencilState = dsDesc;
		psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

		// Blend: 加算（レーザー）
		D3D12_BLEND_DESC blendDesc = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
		blendDesc.RenderTarget[0].BlendEnable = TRUE;
		blendDesc.RenderTarget[0].SrcBlend = D3D12_BLEND_ONE;
		blendDesc.RenderTarget[0].DestBlend = D3D12_BLEND_ONE;
		blendDesc.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
		blendDesc.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
		blendDesc.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_ONE;
		blendDesc.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
		blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
		psoDesc.BlendState = blendDesc;

		hr = device_->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&laserBeamPipelineState_));
		assert(SUCCEEDED(hr));

		// ConstantBuffer
		laserBeamConstantBuffer_ = CreateBufferResource(sizeof(LaserBeamCB));
		laserBeamConstantBuffer_->Map(0, nullptr, &laserBeamMappedData_);

		// VertexBuffer（Quad 6 vertices / Fogと同型）
		struct Vtx { float px, py, pz; float u, v; };
		Vtx v[6] = {
			{-1, -1, 0, 0, 1},
			{-1,  1, 0, 0, 0},
			{ 1,  1, 0, 1, 0},

			{-1, -1, 0, 0, 1},
			{ 1,  1, 0, 1, 0},
			{ 1, -1, 0, 1, 1},
		};

		laserBeamVB_ = CreateBufferResource(sizeof(v));
		void* mapped = nullptr;
		laserBeamVB_->Map(0, nullptr, &mapped);
		memcpy(mapped, v, sizeof(v));
		laserBeamVB_->Unmap(0, nullptr);

		laserBeamVBView_.BufferLocation = laserBeamVB_->GetGPUVirtualAddress();
		laserBeamVBView_.SizeInBytes = (UINT)sizeof(v);
		laserBeamVBView_.StrideInBytes = sizeof(Vtx);

		laserBeamInitialized_ = true;
	}

	void DirectXCommon::InitializeMotionBlurPipeline() {
		if (motionBlurInitialized_) { return; }

		Microsoft::WRL::ComPtr<IDxcBlob> vsBlob =
			CompileShader(L"resources/shaders/CopyImage.VS.hlsl", L"vs_6_0");

		Microsoft::WRL::ComPtr<IDxcBlob> psBlob =
			CompileShader(L"resources/shaders/MotionBlur.PS.hlsl", L"ps_6_0");

		// t0 : 今フレーム
		CD3DX12_DESCRIPTOR_RANGE currentRange{};
		currentRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);

		// t1 : 前フレーム
		CD3DX12_DESCRIPTOR_RANGE previousRange{};
		previousRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1);

		CD3DX12_ROOT_PARAMETER rootParams[3]{};
		rootParams[0].InitAsDescriptorTable(1, &currentRange, D3D12_SHADER_VISIBILITY_PIXEL);
		rootParams[1].InitAsDescriptorTable(1, &previousRange, D3D12_SHADER_VISIBILITY_PIXEL);
		rootParams[2].InitAsConstantBufferView(0, 0, D3D12_SHADER_VISIBILITY_PIXEL);

		D3D12_STATIC_SAMPLER_DESC sampler{};
		sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
		sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
		sampler.MaxLOD = D3D12_FLOAT32_MAX;
		sampler.MinLOD = 0.0f;
		sampler.MipLODBias = 0.0f;
		sampler.MaxAnisotropy = 1;
		sampler.ShaderRegister = 0;
		sampler.RegisterSpace = 0;
		sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

		CD3DX12_ROOT_SIGNATURE_DESC rsDesc{};
		rsDesc.Init(
			3,
			rootParams,
			1,
			&sampler,
			D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT
		);

		Microsoft::WRL::ComPtr<ID3DBlob> rsBlob;
		Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;

		HRESULT hr = D3D12SerializeRootSignature(
			&rsDesc,
			D3D_ROOT_SIGNATURE_VERSION_1,
			&rsBlob,
			&errorBlob
		);
		assert(SUCCEEDED(hr));

		hr = device_->CreateRootSignature(
			0,
			rsBlob->GetBufferPointer(),
			rsBlob->GetBufferSize(),
			IID_PPV_ARGS(&motionBlurRootSignature_)
		);
		assert(SUCCEEDED(hr));

		D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
		psoDesc.pRootSignature = motionBlurRootSignature_.Get();
		psoDesc.VS = { vsBlob->GetBufferPointer(), vsBlob->GetBufferSize() };
		psoDesc.PS = { psBlob->GetBufferPointer(), psBlob->GetBufferSize() };

		psoDesc.InputLayout = { nullptr, 0 };
		psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
		psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;

		psoDesc.NumRenderTargets = 1;
		psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		psoDesc.SampleDesc.Count = 1;

		psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
		psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);

		D3D12_DEPTH_STENCIL_DESC dsDesc{};
		dsDesc.DepthEnable = FALSE;
		dsDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
		dsDesc.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
		dsDesc.StencilEnable = FALSE;

		psoDesc.DepthStencilState = dsDesc;
		psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

		hr = device_->CreateGraphicsPipelineState(
			&psoDesc,
			IID_PPV_ARGS(&motionBlurPipelineState_)
		);
		assert(SUCCEEDED(hr));

		motionBlurConstantBuffer_ = CreateBufferResource(sizeof(MotionBlurCB));
		motionBlurConstantBuffer_->Map(0, nullptr, &motionBlurMappedData_);

		auto* cb = reinterpret_cast<MotionBlurCB*>(motionBlurMappedData_);
		cb->strength = 0.12f;
		cb->padding[0] = 0.0f;
		cb->padding[1] = 0.0f;
		cb->padding[2] = 0.0f;

		motionBlurInitialized_ = true;
	}

	void DirectXCommon::InitializeSpeedLinePipeline() {
		if (speedLineInitialized_) { return; }

		Microsoft::WRL::ComPtr<IDxcBlob> vsBlob =
			CompileShader(L"resources/shaders/CopyImage.VS.hlsl", L"vs_6_0");

		Microsoft::WRL::ComPtr<IDxcBlob> psBlob =
			CompileShader(L"resources/shaders/SpeedLine.PS.hlsl", L"ps_6_0");

		CD3DX12_DESCRIPTOR_RANGE range{};
		range.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);

		CD3DX12_ROOT_PARAMETER rootParams[2]{};
		rootParams[0].InitAsDescriptorTable(1, &range, D3D12_SHADER_VISIBILITY_PIXEL);
		rootParams[1].InitAsConstantBufferView(0, 0, D3D12_SHADER_VISIBILITY_PIXEL);

		D3D12_STATIC_SAMPLER_DESC sampler{};
		sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
		sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
		sampler.MaxLOD = D3D12_FLOAT32_MAX;
		sampler.ShaderRegister = 0;
		sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

		CD3DX12_ROOT_SIGNATURE_DESC rsDesc{};
		rsDesc.Init(
			_countof(rootParams),
			rootParams,
			1,
			&sampler,
			D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT
		);

		Microsoft::WRL::ComPtr<ID3DBlob> rsBlob;
		Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;

		HRESULT hr = D3D12SerializeRootSignature(
			&rsDesc,
			D3D_ROOT_SIGNATURE_VERSION_1,
			&rsBlob,
			&errorBlob
		);
		assert(SUCCEEDED(hr));

		hr = device_->CreateRootSignature(
			0,
			rsBlob->GetBufferPointer(),
			rsBlob->GetBufferSize(),
			IID_PPV_ARGS(&speedLineRootSignature_)
		);
		assert(SUCCEEDED(hr));

		D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
		psoDesc.pRootSignature = speedLineRootSignature_.Get();
		psoDesc.VS = { vsBlob->GetBufferPointer(), vsBlob->GetBufferSize() };
		psoDesc.PS = { psBlob->GetBufferPointer(), psBlob->GetBufferSize() };
		psoDesc.InputLayout = { nullptr, 0 };
		psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
		psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
		psoDesc.NumRenderTargets = 1;
		psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		psoDesc.SampleDesc.Count = 1;
		psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
		psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);

		D3D12_DEPTH_STENCIL_DESC dsDesc{};
		dsDesc.DepthEnable = FALSE;
		dsDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
		dsDesc.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
		dsDesc.StencilEnable = FALSE;
		psoDesc.DepthStencilState = dsDesc;
		psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

		hr = device_->CreateGraphicsPipelineState(
			&psoDesc,
			IID_PPV_ARGS(&speedLinePipelineState_)
		);
		assert(SUCCEEDED(hr));

		speedLineConstantBuffer_ = CreateBufferResource(sizeof(SpeedLineCB));
		speedLineConstantBuffer_->Map(0, nullptr, &speedLineMappedData_);

		auto* cb = reinterpret_cast<SpeedLineCB*>(speedLineMappedData_);
		cb->direction = { 1.0f, 0.0f };
		cb->intensity = 0.0f;
		cb->time = 0.0f;
		cb->density = 42.0f;
		cb->speed = 18.0f;
		cb->width = 0.035f;
		cb->padding = 0.0f;

		speedLineInitialized_ = true;
	}

	void DirectXCommon::ApplyWaterRipple(
		ID3D12Resource* inputTex,
		uint32_t        inputSrvIndex,
		ID3D12Resource* outputTex,
		D3D12_CPU_DESCRIPTOR_HANDLE outputRtv) {

		// ===== 1. 入力テクスチャだけ RT → PS にする =====
		D3D12_RESOURCE_BARRIER barrier{};
		barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
		barrier.Transition.pResource = inputTex;
		barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
		barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
		barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		commandList_->ResourceBarrier(1, &barrier);

		// ===== 2. 出力RTVセット & 描画 =====
		commandList_->OMSetRenderTargets(1, &outputRtv, false, nullptr);

		commandList_->SetGraphicsRootSignature(rippleRootSignature_.Get());
		commandList_->SetPipelineState(ripplePipelineState_.Get());
		commandList_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		if (srvManager_) {
			ID3D12DescriptorHeap* heaps[] = { srvManager_->GetSrvDescriptorHeap().Get() };
			commandList_->SetDescriptorHeaps(1, heaps);
			srvManager_->SetGraphicsRootDescriptorTable(0, inputSrvIndex);
		}

		if (rippleConstantBuffer_) {
			commandList_->SetGraphicsRootConstantBufferView(
				1, rippleConstantBuffer_->GetGPUVirtualAddress());
		}

		commandList_->DrawInstanced(3, 1, 0, 0);

		// ===== 3. 入力テクスチャだけ PS → RT に戻す =====
		barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;

		commandList_->ResourceBarrier(1, &barrier);
	}

	void DirectXCommon::Initialize(WindowsAPI* windowsAPI) {
		//FPS初期化固定
		InitializeFixFPS();

		//NULL検出
		assert(windowsAPI);

		//借りてきたWinAppのインスタンスを記録
		this->windowsAPI_ = windowsAPI;

		// DirectX初期化
		InitializeDevice(); // デバイス初期化
		InitializeCommand(); // コマンド初期化
		GenerateSwapChain(); // スワップチェーン生成
		GenerateZBuffer(); // Zバッファ生成
		GenerateDescpitorHeap(); // デスクリプタヒープ生成
		InitializeRTV(); // RTV初期化
		InitializeDSV(); // DSV初期化
		InitializeFence(); // フェンス初期化
		InitializeViewport(); // ビューポート初期化
		InitializeScissorRect(); // シザー矩形初期化
	}

	void DirectXCommon::InitializeDevice() {
		HRESULT hr;


#ifdef _DEBUG

		if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debugController_)))) {
			//デバッグレイヤーを有効化する
			debugController_->EnableDebugLayer();
			//さらにGPU側でもチェックを行うようにする
			debugController_->SetEnableGPUBasedValidation(TRUE);
		}

#endif



		//DXGIファクトリーの生成
		dxgiFactory_ = nullptr;

		//"HRESULTはWindows系のエラーコード"であり、
		//関数が成功したかどうかを SUCCEEDEDマクロ で判定できる	
		hr = CreateDXGIFactory(IID_PPV_ARGS(&dxgiFactory_));

		//初期化の根本的な部分でエラーが出た場合はプログラムが間違っているか、
		//どうにも出来ない場合が多いので assert にしておく
		assert(SUCCEEDED(hr));

		//良い順にアダプタを頼む
		for (UINT i = 0; dxgiFactory_->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&useAdapter_)) != DXGI_ERROR_NOT_FOUND; ++i) { //アダプターの列挙
			//アダプターの情報を取得する
			DXGI_ADAPTER_DESC3 adapterDesc{};
			hr = useAdapter_->GetDesc3(&adapterDesc);
			assert(SUCCEEDED(hr));//取得できないのは一大事

			//ソフトウェアアダプタでなければ採用
			if (!(adapterDesc.Flags & DXGI_ADAPTER_FLAG3_SOFTWARE)) { //ソフトウェアアダプタでなければ
				//採用したアダプタの情報をログに出力。wstring の方なので注意
				Log(ConvertString(std::format(L"Use Adapter:{}\n", adapterDesc.Description)));
				break;
			}
			useAdapter_ = nullptr;//ソフトウェアアダプタの場合は見なかったことにする
		}
		//適切なアダプタが見つからなかったので起動できない
		assert(useAdapter_ != nullptr);

		device_ = nullptr;
		//機能レベルとログ出力用の文字列
		D3D_FEATURE_LEVEL featureLevels[] = { //試す機能レベル一覧
			D3D_FEATURE_LEVEL_12_2,D3D_FEATURE_LEVEL_12_1,D3D_FEATURE_LEVEL_12_0
		};

		const char* featureLevelStrings[] = { "12.2","12.1","12.0" };
		//高い順に生成できるか試していく
		for (size_t i = 0; _countof(featureLevels); ++i) {
			//採用したアダプターでデバイスを生成
			hr = D3D12CreateDevice(useAdapter_.Get(), featureLevels[i], IID_PPV_ARGS(&device_));
			//指定した機能レベルでデバイスが生成できたかを確認
			if (SUCCEEDED(hr)) {
				//生成できたのでログ出力を行って
				Log(std::format("FeatureLevel : {}\n", featureLevelStrings[i]));
				break;
			}
		}
		//デバイスの生成がうまくいかなかったので起動できない
		assert(device_ != nullptr);
		//初期化完了のログを出す
		Log("Complet create D3D12Device!!!\n");


#ifdef _DEBUG

		// 情報キューを取得してメッセージのフィルタリング設定を行う
		Microsoft::WRL::ComPtr<ID3D12InfoQueue> infoQueue = nullptr;
		if (SUCCEEDED(device_->QueryInterface(IID_PPV_ARGS(&infoQueue)))) {
			infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_CORRUPTION, true);
			infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_ERROR, true);
			infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_WARNING, true);
			D3D12_MESSAGE_ID denyIds[] = { D3D12_MESSAGE_ID_RESOURCE_BARRIER_MISMATCHING_COMMAND_LIST_TYPE };
			D3D12_MESSAGE_SEVERITY severities[] = { D3D12_MESSAGE_SEVERITY_INFO };
			D3D12_INFO_QUEUE_FILTER filter{};
			filter.DenyList.NumIDs = _countof(denyIds);
			filter.DenyList.pIDList = denyIds;
			filter.DenyList.NumSeverities = _countof(severities);
			filter.DenyList.pSeverityList = severities;
			infoQueue->PushStorageFilter(&filter);
		}

#endif
	}

	void DirectXCommon::InitializeCommand() {
		HRESULT hr;

#pragma region commandAllocator
		//コマンドアロケーターを生成する
		hr = device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&commandAllocator_));
		//コマンドアロケーターの生成がうまくいかなかったので起動出来ない
		assert(SUCCEEDED(hr));

#pragma endregion

#pragma region commandList

		//コマンドリストを生成する
		hr = device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, commandAllocator_.Get(), nullptr, IID_PPV_ARGS(&commandList_));
		//コマンドリストの生成がうまくいかなかったので起動出来ない
		assert(SUCCEEDED(hr));

#pragma endregion

#pragma region CommandQueue
		//コマンドキューを生成する
		D3D12_COMMAND_QUEUE_DESC CommandQueueDesc{};
		hr = device_->CreateCommandQueue(&CommandQueueDesc, IID_PPV_ARGS(&commandQueue_));
		//コマンドキューの生成がうまくいかなかったので起動出来ない
		assert(SUCCEEDED(hr));

#pragma endregion
	}

	void DirectXCommon::GenerateSwapChain() {
		HRESULT hr;

#pragma region スワップチェーンの生成
		//スワップチェーンを生成する
		swapChainDesc_.Width = WindowsAPI::GetClientWidth();	//画面の幅。ウィンドウのクライアント領域を同じものにしておく
		swapChainDesc_.Height = WindowsAPI::GetClientHeight();//画面の高さ。ウィンドウのクライアント領域を同じものにしておく
		swapChainDesc_.Format = DXGI_FORMAT_R8G8B8A8_UNORM;	//色の形式
		swapChainDesc_.SampleDesc.Count = 1;	//マルチサンプルしない
		swapChainDesc_.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;	//描画のターゲットとして利用する
		swapChainDesc_.BufferCount = 2;	//ダブルバッファ
		swapChainDesc_.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;	//モニタに写したら、中身を破棄
		//コマンドキュー、ウィンドウハンドル、設定を渡して生成する	
		hr = dxgiFactory_->CreateSwapChainForHwnd(commandQueue_.Get(), windowsAPI_->GetHwnd(), &swapChainDesc_, nullptr, nullptr, reinterpret_cast<IDXGISwapChain1**>(swapChain_.GetAddressOf()));
		assert(SUCCEEDED(hr));

#pragma endregion

	}

	void DirectXCommon::GenerateZBuffer() {
		// device と width, height を正しく設定
		int32_t width = WindowsAPI::GetClientWidth();  // クライアント領域の幅
		int32_t height = WindowsAPI::GetClientHeight(); // クライアント領域の高さ

		// Zバッファ（深度ステンシルテクスチャ）を作成
		depthStencilResource_ = CreateDepthStencilTextureResource(device_, width, height);
	}

	void DirectXCommon::GenerateDescpitorHeap() {
		//DescriptorSizeを取得しておく
		descriptorSizeRTV_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
		descriptorSizeDSV_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);

#pragma region ディスクリプタヒープの生成

		//RTV用のヒープでディスクリプタの数は2。RTVはShader内で触るものではないので、ShaderVisibleはfalse
		rtvDescriptorHeap_ = this->CreateDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 2, false);

#pragma endregion
	}

	void DirectXCommon::ApplyAura(
		ID3D12Resource* inputTex,
		uint32_t        inputSrvIndex,
		ID3D12Resource* outputTex,
		D3D12_CPU_DESCRIPTOR_HANDLE outputRtv) {

		if (!auraInitialized_ || !inputTex || !outputTex) {
			return;
		}

		// 入力だけ RT → PS
		D3D12_RESOURCE_BARRIER barrier{};
		barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		barrier.Transition.pResource = inputTex;
		barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
		barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
		barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		commandList_->ResourceBarrier(1, &barrier);

		// 出力
		commandList_->OMSetRenderTargets(1, &outputRtv, false, nullptr);

		commandList_->SetGraphicsRootSignature(auraRootSignature_.Get());
		commandList_->SetPipelineState(auraPipelineState_.Get());
		commandList_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		if (srvManager_) {
			ID3D12DescriptorHeap* heaps[] = { srvManager_->GetSrvDescriptorHeap().Get() };
			commandList_->SetDescriptorHeaps(1, heaps);
			srvManager_->SetGraphicsRootDescriptorTable(0, inputSrvIndex);
		}

		if (auraConstantBuffer_) {
			commandList_->SetGraphicsRootConstantBufferView(
				1, auraConstantBuffer_->GetGPUVirtualAddress());
		}

		commandList_->DrawInstanced(3, 1, 0, 0);

		// 入力だけ PS → RT
		barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
		commandList_->ResourceBarrier(1, &barrier);
	}

	void DirectXCommon::ApplyMotionBlur(
		ID3D12Resource* inputTex,
		uint32_t        inputSrvIndex,
		ID3D12Resource* outputTex,
		D3D12_CPU_DESCRIPTOR_HANDLE outputRtv) {

		if (!motionBlurInitialized_ ||
			!inputTex ||
			!outputTex ||
			!previousFrameReady_) {
			return;
		}

		// 今フレームだけ RT → PS にする
		D3D12_RESOURCE_BARRIER barrier{};
		barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
		barrier.Transition.pResource = inputTex;
		barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
		barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
		barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		commandList_->ResourceBarrier(1, &barrier);

		commandList_->OMSetRenderTargets(1, &outputRtv, false, nullptr);

		commandList_->SetGraphicsRootSignature(motionBlurRootSignature_.Get());
		commandList_->SetPipelineState(motionBlurPipelineState_.Get());
		commandList_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		if (srvManager_) {
			ID3D12DescriptorHeap* heaps[] = { srvManager_->GetSrvDescriptorHeap().Get() };
			commandList_->SetDescriptorHeaps(1, heaps);

			// t0 : 今フレーム
			srvManager_->SetGraphicsRootDescriptorTable(0, inputSrvIndex);

			// t1 : 前フレーム
			srvManager_->SetGraphicsRootDescriptorTable(1, previousFrameSrvIndex_);
		}

		if (motionBlurConstantBuffer_) {
			commandList_->SetGraphicsRootConstantBufferView(
				2,
				motionBlurConstantBuffer_->GetGPUVirtualAddress()
			);
		}

		commandList_->DrawInstanced(3, 1, 0, 0);

		// 今フレームだけ PS → RT に戻す
		barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
		commandList_->ResourceBarrier(1, &barrier);
	}

	void DirectXCommon::ApplySpeedLine(
		ID3D12Resource* inputTex,
		uint32_t inputSrvIndex,
		ID3D12Resource* outputTex,
		D3D12_CPU_DESCRIPTOR_HANDLE outputRtv
	) {
		if (!speedLineInitialized_ || !inputTex || !outputTex) {
			return;
		}

		D3D12_RESOURCE_BARRIER barrier{};
		barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
		barrier.Transition.pResource = inputTex;
		barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
		barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
		barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		commandList_->ResourceBarrier(1, &barrier);

		commandList_->OMSetRenderTargets(1, &outputRtv, false, nullptr);

		commandList_->SetGraphicsRootSignature(speedLineRootSignature_.Get());
		commandList_->SetPipelineState(speedLinePipelineState_.Get());
		commandList_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		if (srvManager_) {
			ID3D12DescriptorHeap* heaps[] = { srvManager_->GetSrvDescriptorHeap().Get() };
			commandList_->SetDescriptorHeaps(1, heaps);
			srvManager_->SetGraphicsRootDescriptorTable(0, inputSrvIndex);
		}

		if (speedLineConstantBuffer_) {
			commandList_->SetGraphicsRootConstantBufferView(
				1,
				speedLineConstantBuffer_->GetGPUVirtualAddress()
			);
		}

		commandList_->DrawInstanced(3, 1, 0, 0);

		barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
		commandList_->ResourceBarrier(1, &barrier);
	}

	void DirectXCommon::CopyCurrentFrameToPreviousFrame(ID3D12Resource* inputTex) {
		if (!inputTex || !previousFrameTextureResource_) {
			return;
		}

		D3D12_RESOURCE_BARRIER barriers[2]{};

		// コピー元 RT → COPY_SOURCE
		barriers[0].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		barriers[0].Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
		barriers[0].Transition.pResource = inputTex;
		barriers[0].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
		barriers[0].Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
		barriers[0].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;

		// コピー先 現在状態 → COPY_DEST
		barriers[1].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		barriers[1].Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
		barriers[1].Transition.pResource = previousFrameTextureResource_.Get();
		barriers[1].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
		barriers[1].Transition.StateBefore = previousFrameState_;
		barriers[1].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;

		commandList_->ResourceBarrier(2, barriers);

		commandList_->CopyResource(previousFrameTextureResource_.Get(), inputTex);

		// コピー元 COPY_SOURCE → RT
		barriers[0].Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE;
		barriers[0].Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;

		// コピー先 COPY_DEST → PS
		barriers[1].Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
		barriers[1].Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;

		commandList_->ResourceBarrier(2, barriers);

		previousFrameState_ = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		previousFrameReady_ = true;
	}

	void DirectXCommon::DrawAuraVolume(
		const Matrix4x4& viewProj,
		const Vector3& centerWS,
		float radius,
		float height,
		uint32_t sliceCount,
		float time,
		const Vector3& color,
		float intensity,
		float noiseScale,
		float noiseSpeed,
		float rimPower,
		float alphaBase) {
		if (!auraVolumeInitialized_) { InitializeAuraVolumePipeline(); }
		if (!auraVolumeMappedData_) { return; }
		if (!commandList_) { return; }

		// CB更新
		auto* cb = reinterpret_cast<AuraVolumeCB*>(auraVolumeMappedData_);
		cb->ViewProj = viewProj;
		cb->CenterWS = centerWS;
		cb->Radius = radius;
		cb->Height = height;
		cb->SliceCount = sliceCount;
		cb->Time = time;
		cb->_pad0 = 0.0f;

		cb->Color = color;
		cb->Intensity = intensity;

		cb->NoiseScale = noiseScale;
		cb->NoiseSpeed = noiseSpeed;
		cb->RimPower = rimPower;
		cb->AlphaBase = alphaBase;

		// パイプライン
		commandList_->SetGraphicsRootSignature(auraVolumeRootSignature_.Get());
		commandList_->SetPipelineState(auraVolumePipelineState_.Get());
		commandList_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		commandList_->IASetVertexBuffers(0, 1, &auraVolumeVBView_);

		// b0
		commandList_->SetGraphicsRootConstantBufferView(
			0, auraVolumeConstantBuffer_->GetGPUVirtualAddress());

		// 描画（6頂点のQuadを sliceCount 枚インスタンス）
		commandList_->DrawInstanced(6, sliceCount, 0, 0);
	}

	void DirectXCommon::DrawFogVolume(
		const Matrix4x4& viewProj,
		const Vector3& centerWS,
		const Vector3& halfSizeWS,
		const Vector3& camRightWS,
		const Vector3& camUpWS,
		const Vector3& camFwdWS,
		uint32_t sliceCount,
		float time,
		const Vector3& fogColor,
		float density,
		float noiseScale,
		float noiseSpeed,
		float softness,
		float fogStart,
		float fogEnd,
		float noiseStrength,
		float worldScale,
		const Vector3& worldPos) {

		if (!fogVolumeInitialized_) { InitializeFogVolumePipeline(); }

		auto* cb = reinterpret_cast<FogVolumeCB*>(fogVolumeMappedData_);
		cb->ViewProj = viewProj;

		cb->CenterWS = centerWS;
		cb->_pad0 = 0.0f;

		cb->HalfSizeWS = halfSizeWS;
		cb->Density = density;

		cb->CamRightWS = camRightWS; cb->_pad1 = 0.0f;
		cb->CamUpWS = camUpWS;       cb->_pad2 = 0.0f;
		cb->CamFwdWS = camFwdWS;     cb->_pad3 = 0.0f;

		cb->SliceCount = sliceCount;
		cb->Time = time;
		cb->NoiseScale = noiseScale;
		cb->NoiseSpeed = noiseSpeed;

		cb->FogColor = fogColor;
		cb->Softness = softness;

		cb->FogStart = 0.15f;      // 下側が濃くなる開始（0..1）
		cb->FogEnd = 0.95f;      // 濃くなる上限（0..1）
		cb->NoiseStrength = 0.55f; // Fog.PSと同じ感じ
		cb->WorldScale = 1.0f;     // ノイズ座標のスケール
		cb->WorldPos = centerWS;   // とりあえず中心基準が分かりやすい

		cb->FogColor = fogColor;
		cb->Softness = softness;

		cb->FogStart = fogStart;
		cb->FogEnd = fogEnd;
		cb->NoiseStrength = noiseStrength;
		cb->WorldScale = worldScale;
		cb->WorldPos = worldPos;

		commandList_->SetGraphicsRootSignature(fogVolumeRootSignature_.Get());
		commandList_->SetPipelineState(fogVolumePipelineState_.Get());
		commandList_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		commandList_->IASetVertexBuffers(0, 1, &fogVolumeVBView_);
		commandList_->SetGraphicsRootConstantBufferView(0, fogVolumeConstantBuffer_->GetGPUVirtualAddress());

		// 6頂点 × sliceCount インスタンス
		commandList_->DrawInstanced(6, (UINT)std::max(sliceCount, 1u), 0, 0);
	}

	void DirectXCommon::DrawSmokeVolume(
		const Matrix4x4& viewProj,
		const Vector3& centerWS,
		const Vector3& halfSizeWS,
		const Vector3& camRightWS,
		const Vector3& camUpWS,
		const Vector3& camFwdWS,
		uint32_t sliceCount,
		float time,
		const Vector3& smokeColor,
		float density,
		float baseScale,
		float detailScale,
		float detailStrength,
		float threshold,
		float softness,
		float flowSpeed,
		float riseSpeed,
		float alphaMax,
		float worldScale,
		const Vector3& worldPos) {

		if (!smokeVolumeInitialized_) { InitializeSmokeVolumePipeline(); }

		auto* cb = smokeVolumeCB_;
		cb->ViewProj = viewProj;

		cb->CenterWS = centerWS;
		cb->HalfSizeWS = halfSizeWS;
		cb->Density = density;

		cb->CamRightWS = camRightWS;
		cb->CamUpWS = camUpWS;
		cb->CamFwdWS = camFwdWS;

		cb->SliceCount = sliceCount;
		cb->Time = time;

		cb->BaseScale = baseScale * worldScale;
		cb->FlowSpeed = flowSpeed;

		cb->DetailScale = detailScale * worldScale;
		cb->DetailStrength = detailStrength;
		cb->Threshold = threshold;
		cb->Softness = softness;

		cb->SmokeColor = smokeColor;
		cb->AlphaMax = alphaMax;

		cb->RiseSpeed = riseSpeed;

		commandList_->SetGraphicsRootSignature(smokeVolumeRootSignature_.Get());
		commandList_->SetPipelineState(smokeVolumePipelineState_.Get());
		commandList_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		commandList_->IASetVertexBuffers(0, 1, &smokeVolumeVBView_);
		commandList_->SetGraphicsRootConstantBufferView(0, smokeVolumeConstantBuffer_->GetGPUVirtualAddress());

		commandList_->DrawInstanced(6, (UINT)std::max(sliceCount, 1u), 0, 0);
	}

	void TKM::DirectXCommon::DrawLaserBeamVolume(
		const Matrix4x4& viewProj,
		const Vector3& startWS,
		const Vector3& endWS,
		float radius,
		const Vector3& camRightWS,
		const Vector3& camUpWS,
		const Vector3& camFwdWS,
		uint32_t sliceCount,
		float time,
		const Vector3& color,
		float intensity,
		float coreSharpness,
		float edgeSoftness,
		float noiseScale,
		float noiseSpeed,
		uint32_t telegraph) {

		if (!laserBeamInitialized_) { InitializeLaserBeamPipeline(); }
		if (!laserBeamMappedData_) { return; }

		auto* cb = reinterpret_cast<LaserBeamCB*>(laserBeamMappedData_);
		cb->ViewProj = viewProj;
		cb->StartWS = startWS;
		cb->Radius = radius;
		cb->EndWS = endWS;
		cb->Intensity = intensity;

		cb->CamRightWS = camRightWS;
		cb->CamUpWS = camUpWS;
		cb->CamFwdWS = camFwdWS;

		cb->SliceCount = sliceCount;
		cb->Time = time;
		cb->CoreSharpness = coreSharpness;
		cb->EdgeSoftness = edgeSoftness;

		cb->Color = color;
		cb->NoiseScale = noiseScale;
		cb->NoiseSpeed = noiseSpeed;
		cb->Telegraph = telegraph;

		ID3D12GraphicsCommandList* cmd = commandList_.Get();

		cmd->SetGraphicsRootSignature(laserBeamRootSignature_.Get());
		cmd->SetPipelineState(laserBeamPipelineState_.Get());

		cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		cmd->IASetVertexBuffers(0, 1, &laserBeamVBView_);

		cmd->SetGraphicsRootConstantBufferView(0, laserBeamConstantBuffer_->GetGPUVirtualAddress());

		// 6 vertices * sliceCount instances
		cmd->DrawInstanced(6, std::max(1u, sliceCount), 0, 0);
	}

	void DirectXCommon::DrawPostEffectToSwapchain() {

		// CopyImage パイプラインが未初期化なら初期化
		if (!copyImageInitialized_) {
			InitializeCopyImagePipeline();
		}

		// オフスク2枚がなければ従来どおり
		if (!renderTextureResource_ || !postEffectTextureResource_) {
			DrawRenderTextureToSwapchain();
			return;
		}

		// チェーン用の src/dst
		ID3D12Resource* srcTex = renderTextureResource_.Get();
		uint32_t        srcSrv = renderTextureSrvIndex_;
		ID3D12Resource* dstTex = postEffectTextureResource_.Get();
		uint32_t        dstSrv = postEffectSrvIndex_;

		// dstTex に対応する RTV を返すヘルパー
		auto getRtvFor = [&](ID3D12Resource* tex) {
			if (tex == renderTextureResource_.Get()) {
				return rtvHandles_[2]; // RenderTexture 用
			} else {
				return rtvHandles_[3]; // PostEffectTexture 用
			}
			};

		// 1. RadialBlur
		if (ShouldApplyPostEffect(postEffectPreview_, PostEffectPreview::RadialBlur, radialBlurEffect_ && radialBlurEffect_->IsActive())) {
			if (!radialBlurInitialized_) {
				InitializeRadialBlurPipeline();
			}
			ApplyRadialBlur(srcTex, srcSrv, dstTex, getRtvFor(dstTex));
			std::swap(srcTex, dstTex);
			std::swap(srcSrv, dstSrv);
		}

		// 2. Ripple
		if (ShouldApplyPostEffect(postEffectPreview_, PostEffectPreview::Ripple, rippleEffect_ && rippleEffect_->IsActive())) {
			if (!rippleInitialized_) {
				InitializeWaterRipplePipeline();
			}
			ApplyWaterRipple(srcTex, srcSrv, dstTex, getRtvFor(dstTex));
			std::swap(srcTex, dstTex);
			std::swap(srcSrv, dstSrv);
		}

		// 3. Vignetting
		if (ShouldApplyPostEffect(postEffectPreview_, PostEffectPreview::Vignetting, vignettingEffect_ && vignettingEffect_->IsActive())) {
			if (!vignettingInitialized_) {
				InitializeVignettingPipeline();
			}
			ApplyVignetting(srcTex, srcSrv, dstTex, getRtvFor(dstTex));
			std::swap(srcTex, dstTex);
			std::swap(srcSrv, dstSrv);
		}

		// 4. Aura
		if (ShouldApplyPostEffect(postEffectPreview_, PostEffectPreview::Aura, auraEffect_ && auraEffect_->IsActive())) {
			if (!auraInitialized_) {
				InitializeAuraPipeline();
			}
			ApplyAura(srcTex, srcSrv, dstTex, getRtvFor(dstTex));
			std::swap(srcTex, dstTex);
			std::swap(srcSrv, dstSrv);
		}

		// 5. Fog
		if (ShouldApplyPostEffect(postEffectPreview_, PostEffectPreview::Fog, fogEffect_ && fogEffect_->IsActive())) {
			if (!fogInitialized_) {
				InitializeFogPipeline();
			}
			ApplyFog(srcTex, srcSrv, dstTex, getRtvFor(dstTex));
			std::swap(srcTex, dstTex);
			std::swap(srcSrv, dstSrv);
		}

		// 6. Noise
		if (ShouldApplyPostEffect(postEffectPreview_, PostEffectPreview::Noise, noiseEffect_ && noiseEffect_->IsActive())) {
			if (!noiseInitialized_) {
				InitializeNoisePipeline();
			}
			ApplyNoise(srcTex, srcSrv, dstTex, getRtvFor(dstTex));
			std::swap(srcTex, dstTex);
			std::swap(srcSrv, dstSrv);
		}

		// 7. SpeedLine
		if (ShouldApplyPostEffect(postEffectPreview_, PostEffectPreview::SpeedLine, speedLineEffect_ && speedLineEffect_->IsActive())) {
			if (!speedLineInitialized_) {
				InitializeSpeedLinePipeline();
			}
			ApplySpeedLine(srcTex, srcSrv, dstTex, getRtvFor(dstTex));
			std::swap(srcTex, dstTex);
			std::swap(srcSrv, dstSrv);
		}

		// 8. MotionBlur
		if (ShouldApplyPostEffect(postEffectPreview_, PostEffectPreview::MotionBlur, motionBlurEffect_ && motionBlurEffect_->IsActive())) {
			if (!motionBlurInitialized_) { InitializeMotionBlurPipeline(); }
			// 選択切り替え直後は履歴を用意する。未描画のdstへ入れ替えない。
			if (previousFrameReady_) {
				ApplyMotionBlur(srcTex, srcSrv, dstTex, getRtvFor(dstTex));
				std::swap(srcTex, dstTex);
				std::swap(srcSrv, dstSrv);
			}
		}

		if (postEffectPreview_ == PostEffectPreview::Comic) {
			InitializeComicPipeline();
			ApplyComic(srcTex, srcSrv, dstTex, getRtvFor(dstTex));
			std::swap(srcTex, dstTex);
			std::swap(srcSrv, dstSrv);
		}

		// 最後は srcTex を Swapchain へ
		DrawTextureToSwapchain(srcTex, srcSrv);
		// 今フレームの最終結果を次フレーム用に保存
		CopyCurrentFrameToPreviousFrame(srcTex);
	}


	Microsoft::WRL::ComPtr<IDxcBlob> DirectXCommon::CompileShader(const std::wstring& filePath, const wchar_t* profile) {
		using Microsoft::WRL::ComPtr;
		struct CompilerContext {
			ComPtr<IDxcUtils> utils;
			ComPtr<IDxcCompiler3> compiler;
			ComPtr<IDxcIncludeHandler> includes;
		};
		thread_local CompilerContext context = [] {
			CompilerContext result;
			if (FAILED(DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&result.utils)))
				|| FAILED(DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&result.compiler)))
				|| FAILED(result.utils->CreateDefaultIncludeHandler(&result.includes))) {
				throw std::runtime_error("Could not initialize DXC");
			}
			return result;
		}();
		Log(ConvertString(std::format(L"Begin CompileShader, path:{}, profile:{}\n", filePath, profile)));

		// シェーダソースコードを読み込む
		Microsoft::WRL::ComPtr<IDxcBlobEncoding> shaderSource = nullptr;
		HRESULT hr = context.utils->LoadFile(filePath.c_str(), nullptr, &shaderSource);
		assert(SUCCEEDED(hr));
		// シェーダソースコードをコンパイルする
		DxcBuffer shaderSourceBuffer;
		shaderSourceBuffer.Ptr = shaderSource->GetBufferPointer();
		shaderSourceBuffer.Size = shaderSource->GetBufferSize();
		shaderSourceBuffer.Encoding = DXC_CP_UTF8;

		// コンパイルオプションの設定
		LPCWSTR arguments[] = {
			filePath.c_str(),
			L"-E", L"main",
			L"-T", profile,
			L"-Zi", L"-Qembed_debug",
			L"-Od",
			L"-Zpr"
		};

		// コンパイル実行
		Microsoft::WRL::ComPtr<IDxcResult> shaderResult = nullptr;
		// includeHandlerから生のポインタを取得
		hr = context.compiler->Compile(
			&shaderSourceBuffer,
			arguments,
			_countof(arguments),
			context.includes.Get(),
			IID_PPV_ARGS(&shaderResult)
		);

		assert(SUCCEEDED(hr));

		// コンパイル結果の取得とログ出力
		Microsoft::WRL::ComPtr<IDxcBlobUtf8> shaderError = nullptr;
		shaderResult->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&shaderError), nullptr);
		if (shaderError != nullptr && shaderError->GetStringLength() != 0) {
			Log(shaderError->GetStringPointer());
			assert(false);
		}

		// コンパイル結果のバイナリを取得
		Microsoft::WRL::ComPtr<IDxcBlob> shaderBlob = nullptr;
		hr = shaderResult->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&shaderBlob), nullptr);
		assert(SUCCEEDED(hr));

		Log(ConvertString(std::format(L"Compile Succeeded, path:{}, profile:{}\n", filePath, profile)));

		return shaderBlob;
	}

	Microsoft::WRL::ComPtr<ID3D12Resource> DirectXCommon::CreateBufferResource(size_t sizeInBytes) {
		HRESULT hr;

		// **256 バイト単位に揃える**
		sizeInBytes = ALIGN256(sizeInBytes);

		// 頂点リソース用のヒープの設定
		D3D12_HEAP_PROPERTIES uploadHeapProperties{};
		uploadHeapProperties.Type = D3D12_HEAP_TYPE_UPLOAD;

		// 頂点リソースの設定
		D3D12_RESOURCE_DESC vertexResourceDesc{};
		vertexResourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
		vertexResourceDesc.Width = sizeInBytes; // **256 バイトアライメント済み**
		vertexResourceDesc.Height = 1;
		vertexResourceDesc.DepthOrArraySize = 1;
		vertexResourceDesc.MipLevels = 1;
		vertexResourceDesc.SampleDesc.Count = 1;
		vertexResourceDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

		// 実際に頂点リソースを作る
		Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource = nullptr;
		hr = device_->CreateCommittedResource( // ヒープの設定
			&uploadHeapProperties,
			D3D12_HEAP_FLAG_NONE,
			&vertexResourceDesc,
			D3D12_RESOURCE_STATE_GENERIC_READ,
			nullptr,
			IID_PPV_ARGS(&vertexResource)
		);
		assert(SUCCEEDED(hr));

		return vertexResource;
	}

	Microsoft::WRL::ComPtr<ID3D12Resource> DirectXCommon::CreateTextureResource(const DirectX::TexMetadata& metadata) {
		//metadataを基にResourceの設定
		D3D12_RESOURCE_DESC resourceDesc{};
		resourceDesc.Width = UINT(metadata.width);//Textureの幅
		resourceDesc.Height = UINT(metadata.height);//Textureの高さ
		resourceDesc.MipLevels = UINT(metadata.mipLevels);//mipmapの数
		resourceDesc.DepthOrArraySize = UINT(metadata.arraySize);//奥行き or 配列Textureの配列数
		resourceDesc.Format = metadata.format;//TextureのFormat
		resourceDesc.SampleDesc.Count = 1;//サンプリングカウント。1固定
		resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION(metadata.dimension);//Textureの次元数。

		//利用するHeapの作成。非常に特殊な運用。
		D3D12_HEAP_PROPERTIES heapProperties{};
		heapProperties.Type = D3D12_HEAP_TYPE_CUSTOM;//細かい設定を行う
		heapProperties.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_WRITE_BACK;//WriteBackポリシーでCPUアクセス可能
		heapProperties.MemoryPoolPreference = D3D12_MEMORY_POOL_L0;//プロセッサの近くに配置

		//Resourceの生成
		Microsoft::WRL::ComPtr<ID3D12Resource> resource = nullptr;
		HRESULT hr = device_->CreateCommittedResource(
			&heapProperties,//Heapの設定
			D3D12_HEAP_FLAG_NONE,//Heapの特殊な設定。特になし
			&resourceDesc,//Resourceの設定
			D3D12_RESOURCE_STATE_COPY_DEST,//初回のResourceState。	Textureは基本読むだけ
			nullptr,//Clear最適値。使わないのでnullptr
			IID_PPV_ARGS(&resource)//作成するResourceポインタへのポインタ
		);
		assert(SUCCEEDED(hr));
		return resource;
	}

	[[nodiscard]]
	Microsoft::WRL::ComPtr<ID3D12Resource> DirectXCommon::UploadTextureData(ID3D12Resource* texture, const DirectX::ScratchImage& mipImages) {
		//SubresourceDataの配列を用意して、画像データを詰め込む
		std::vector<D3D12_SUBRESOURCE_DATA> subresources;
		DirectX::PrepareUpload(device_.Get(), mipImages.GetImages(), mipImages.GetImageCount(), mipImages.GetMetadata(), subresources);
		uint64_t intermediateSize = GetRequiredIntermediateSize(texture, 0, UINT(subresources.size()));
		Microsoft::WRL::ComPtr<ID3D12Resource> intermediateResource = CreateBufferResource(intermediateSize);
		UpdateSubresources(commandList_.Get(), texture, intermediateResource.Get(), 0, 0, UINT(subresources.size()), subresources.data());
		// textureへの状態遷移 -> D3D12_RESOURCE_STATE_COPY_DESTからD3D12_RESOURCE_STATE_GENERIC_READへResourceStateを変更する
		D3D12_RESOURCE_BARRIER barrier{};
		barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
		barrier.Transition.pResource = texture;
		barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
		barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
		barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_GENERIC_READ;
		commandList_->ResourceBarrier(1, &barrier);
		return intermediateResource;
	}

	void DirectXCommon::InitializeRTV() {
		HRESULT hr;

		rtvHeap_ = this->CreateDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 4, false); // RTV用のヒープを作成

#pragma region SwapChainからResourceを引っ張ってくる

		//SwapChainからResourceを引っ張ってくる
		hr = swapChain_->GetBuffer(0, IID_PPV_ARGS(&swapChainResources_[0]));
		//うまく取得できなければ起動できない
		assert(SUCCEEDED(hr));
		hr = swapChain_->GetBuffer(1, IID_PPV_ARGS(&swapChainResources_[1]));
		assert(SUCCEEDED(hr));

#pragma endregion

		//RTVの設定
		rtvDesc_.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;	//出力結果をSRGBに変換して書き込む
		rtvDesc_.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;	//2dテスクチャとして書き込む
		//ディスクリプタの先頭を取得する
		rtvStartHandle_ = rtvHeap_->GetCPUDescriptorHandleForHeapStart();

		//裏表の2つ分
		//RTVを2つ作るのでディスクリプタを2つ用意
		// rtvHandles[0] に最初のデスクリプタハンドルを設定
		rtvHandles_[0] = rtvStartHandle_;

		// デスクリプタのサイズを取得
		UINT descriptorSize = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

		// rtvHandles[1] に、最初のハンドルからのオフセットを設定
		rtvHandles_[1].ptr = rtvHandles_[0].ptr + descriptorSize;

		//2つ目を作る
		device_->CreateRenderTargetView(swapChainResources_[0].Get(), &rtvDesc_, rtvHandles_[0]);
		device_->CreateRenderTargetView(swapChainResources_[1].Get(), &rtvDesc_, rtvHandles_[1]);
	}

	void DirectXCommon::InitializeDSV() {
		//DepthStencilTextureをウィンドウのサイズで作成
		depthStencilResource_ = CreateDepthStencilTextureResource(device_.Get(), WindowsAPI::GetClientWidth(), WindowsAPI::GetClientHeight());

		//DSV用のHeapでDiscriptorの数は1。DSVはShader内で触るものではないので、ShaderVisibleはfalse
		dsvDescriptorHeap_ = this->CreateDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1, false);

		//DSVの設定
		dsvDesc_.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;//Format。基本的にはResourceに合わせる
		dsvDesc_.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;//2dTexture
		//DSVHeapの先頭にDSVを作る
		device_->CreateDepthStencilView(depthStencilResource_.Get(), &dsvDesc_, dsvDescriptorHeap_->GetCPUDescriptorHandleForHeapStart());
	}

	void DirectXCommon::InitializeFence() {
		HRESULT hr;

		//フェンスの生成
		fence_ = nullptr;
		fenceValue_ = 0;
		hr = device_->CreateFence(fenceValue_, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_));
		assert(SUCCEEDED(hr));

		fenceEvent_ = CreateEvent(NULL, FALSE, FALSE, NULL); // フェンス完了通知用イベントの作成
		assert(fenceEvent_ != nullptr);
	}

	void DirectXCommon::InitializeViewport() {
		//ビューポート矩形の設定
		viewport_.Width = static_cast<float>(WindowsAPI::GetClientWidth());
		viewport_.Height = static_cast<float>(WindowsAPI::GetClientHeight());
		viewport_.TopLeftX = 0;
		viewport_.TopLeftY = 0;
		viewport_.MinDepth = 0.0f;
		viewport_.MaxDepth = 1.0f;
	}

	void DirectXCommon::InitializeScissorRect() {
		//シザリング矩形の設定
		scissorRect_.left = 0;
		scissorRect_.right = WindowsAPI::GetClientWidth();
		scissorRect_.top = 0;
		scissorRect_.bottom = WindowsAPI::GetClientHeight();
	}

	void DirectXCommon::InitializeNoisePipeline() {
		if (noiseInitialized_) { return; }

		Microsoft::WRL::ComPtr<IDxcBlob> vsBlob =
			CompileShader(L"resources/shaders/CopyImage.VS.hlsl", L"vs_6_0");
		Microsoft::WRL::ComPtr<IDxcBlob> psBlob =
			CompileShader(L"resources/shaders/Noise.PS.hlsl", L"ps_6_0");

		// t0 : 入力テクスチャ
		CD3DX12_DESCRIPTOR_RANGE range{};
		range.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);

		CD3DX12_ROOT_PARAMETER rootParams[2]{};
		rootParams[0].InitAsDescriptorTable(1, &range, D3D12_SHADER_VISIBILITY_PIXEL);
		rootParams[1].InitAsConstantBufferView(0);

		D3D12_STATIC_SAMPLER_DESC sampler{};
		sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
		sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
		sampler.MaxLOD = D3D12_FLOAT32_MAX;
		sampler.MinLOD = 0.0f;
		sampler.MipLODBias = 0.0f;
		sampler.MaxAnisotropy = 1;
		sampler.ShaderRegister = 0;
		sampler.RegisterSpace = 0;
		sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

		CD3DX12_ROOT_SIGNATURE_DESC rsDesc{};
		rsDesc.Init(
			2,
			rootParams,
			1,
			&sampler,
			D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT
		);

		Microsoft::WRL::ComPtr<ID3DBlob> rsBlob;
		Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
		HRESULT hr = D3D12SerializeRootSignature(
			&rsDesc,
			D3D_ROOT_SIGNATURE_VERSION_1,
			&rsBlob,
			&errorBlob
		);
		assert(SUCCEEDED(hr));

		hr = device_->CreateRootSignature(
			0,
			rsBlob->GetBufferPointer(),
			rsBlob->GetBufferSize(),
			IID_PPV_ARGS(&noiseRootSignature_)
		);
		assert(SUCCEEDED(hr));

		D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
		psoDesc.pRootSignature = noiseRootSignature_.Get();
		psoDesc.VS = { vsBlob->GetBufferPointer(), vsBlob->GetBufferSize() };
		psoDesc.PS = { psBlob->GetBufferPointer(), psBlob->GetBufferSize() };
		psoDesc.InputLayout = { nullptr, 0 };
		psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
		psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
		psoDesc.NumRenderTargets = 1;
		psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		psoDesc.SampleDesc.Count = 1;
		psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
		psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);

		D3D12_DEPTH_STENCIL_DESC dsDesc{};
		dsDesc.DepthEnable = FALSE;
		dsDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
		dsDesc.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
		dsDesc.StencilEnable = FALSE;
		psoDesc.DepthStencilState = dsDesc;
		psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

		hr = device_->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&noisePipelineState_));
		assert(SUCCEEDED(hr));

		noiseConstantBuffer_ = CreateBufferResource(ALIGN256(sizeof(NoiseCB)));
		assert(noiseConstantBuffer_);

		hr = noiseConstantBuffer_->Map(0, nullptr, &noiseMappedData_);
		assert(SUCCEEDED(hr));

		auto* cb = reinterpret_cast<NoiseCB*>(noiseMappedData_);
		cb->Time = 0.0f;
		cb->Intensity = 0.0f;
		cb->LineDensity = 180.0f;
		cb->LineSpeed = 8.0f;
		cb->BlockScale = 32.0f;
		cb->BlockShift = 0.03f;
		cb->RGBShift = 0.006f;
		cb->Flash = 0.08f;
		cb->Resolution = {
			static_cast<float>(WindowsAPI::GetClientWidth()),
			static_cast<float>(WindowsAPI::GetClientHeight())
		};

		noiseInitialized_ = true;
	}

	void DirectXCommon::ApplyNoise(
		ID3D12Resource* inputTex,
		uint32_t        inputSrvIndex,
		ID3D12Resource* outputTex,
		D3D12_CPU_DESCRIPTOR_HANDLE outputRtv) {

		if (!noiseInitialized_ || !inputTex || !outputTex) {
			return;
		}

		D3D12_RESOURCE_BARRIER barrier{};
		barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
		barrier.Transition.pResource = inputTex;
		barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
		barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
		barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		commandList_->ResourceBarrier(1, &barrier);

		commandList_->OMSetRenderTargets(1, &outputRtv, false, nullptr);

		commandList_->SetGraphicsRootSignature(noiseRootSignature_.Get());
		commandList_->SetPipelineState(noisePipelineState_.Get());
		commandList_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		if (srvManager_) {
			ID3D12DescriptorHeap* heaps[] = { srvManager_->GetSrvDescriptorHeap().Get() };
			commandList_->SetDescriptorHeaps(1, heaps);
			srvManager_->SetGraphicsRootDescriptorTable(0, inputSrvIndex);
		}

		if (noiseConstantBuffer_) {
			commandList_->SetGraphicsRootConstantBufferView(
				1,
				noiseConstantBuffer_->GetGPUVirtualAddress()
			);
		}

		commandList_->DrawInstanced(3, 1, 0, 0);

		barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
		commandList_->ResourceBarrier(1, &barrier);
	}

	void DirectXCommon::SetVignettingParam(
		const Vector4& color, float intensity, float radius, float softness) {
		if (!vignettingMappedData_) { return; }

		auto* cb = reinterpret_cast<VignettingCB*>(vignettingMappedData_);
		cb->color = color;
		cb->intensity = intensity;
		cb->radius = radius;
		cb->softness = softness;
	}

	void DirectXCommon::SetWaterRippleParam(
		const Vector2& centerUV,
		float radius,
		float amplitude,
		float frequency,
		float width,
		const Vector3& color,
		float colorIntensity) {
		if (!rippleMappedData_) return;

		auto* cb = reinterpret_cast<WaterRippleCB*>(rippleMappedData_);
		cb->center = centerUV;
		cb->radius = radius;
		cb->amplitude = amplitude;
		cb->frequency = frequency;
		cb->width = width;
		cb->color = color;
		cb->colorIntensity = colorIntensity;
	}

	void DirectXCommon::SetFogParam(const Vector3& color,
		float density, float start, float end,
		float noiseScale, float noiseStrength,
		float time,
		const Vector3& worldPos, float worldScale) {

		if (!fogMappedData_) { return; }

		auto* cb = reinterpret_cast<FogCB*>(fogMappedData_);
		cb->FogColor = color;
		cb->FogDensity = density;
		cb->FogStart = start;
		cb->FogEnd = end;
		cb->NoiseScale = noiseScale;
		cb->NoiseStrength = noiseStrength;
		cb->Time = time;
		cb->worldScale = worldScale;
		cb->worldPos = worldPos;
	}

	void DirectXCommon::SetAuraParam(
		const Vector2& centerUV,
		const Vector2& topUV,
		const Vector2& bottomUV,
		float aspect,
		float time,
		float radius,
		float intensity,
		float useRing,
		float ringRadius,
		float ringWidth,
		const Vector3& colorA,
		const Vector3& colorB,
		float mix,
		float taper,
		float noiseScale,
		float noiseSpeed,
		float flameStrength,
		float edgePower,
		float verticalFade) {
		if (!auraInitialized_) { InitializeAuraPipeline(); }
		if (!auraMappedData_) { return; }

		auto* cb = reinterpret_cast<AuraCB*>(auraMappedData_);
		cb->CenterUV = centerUV;
		cb->TopUV = topUV;
		cb->BottomUV = bottomUV;
		cb->Aspect = aspect;

		cb->Time = time;
		cb->Radius = radius;

		cb->Intensity = intensity;
		cb->UseRing = useRing;
		cb->RingRadius = ringRadius;
		cb->RingWidth = ringWidth;

		cb->ColorA = colorA;
		cb->ColorB = colorB;
		cb->Mix = mix;

		cb->Taper = taper;
		cb->NoiseScale = noiseScale;
		cb->NoiseSpeed = noiseSpeed;
		cb->FlameStrength = flameStrength;
		cb->EdgePower = edgePower;
		cb->VerticalFade = verticalFade;
	}

	void DirectXCommon::SetNoiseParam(
		float time,
		float intensity,
		float lineDensity,
		float lineSpeed,
		float blockScale,
		float blockShift,
		float rgbShift,
		float flash,
		const Vector2& resolution) {

		if (!noiseMappedData_) { return; }

		auto* cb = reinterpret_cast<NoiseCB*>(noiseMappedData_);
		cb->Time = time;
		cb->Intensity = intensity;
		cb->LineDensity = lineDensity;
		cb->LineSpeed = lineSpeed;
		cb->BlockScale = blockScale;
		cb->BlockShift = blockShift;
		cb->RGBShift = rgbShift;
		cb->Flash = flash;
		cb->Resolution = resolution;
	}

	void DirectXCommon::SetMotionBlurParam(float strength) {
		if (!motionBlurMappedData_) { return; }

		auto* cb = reinterpret_cast<MotionBlurCB*>(motionBlurMappedData_);
		cb->strength = strength;
		cb->padding[0] = 0.0f;
		cb->padding[1] = 0.0f;
		cb->padding[2] = 0.0f;
	}

	void DirectXCommon::SetSpeedLineEffect(TKM::SpeedLineEffect* effect) {
		speedLineEffect_ = effect;
	}

	void DirectXCommon::SetSpeedLineParam(
		const Vector2& direction,
		float intensity,
		float time,
		float density,
		float speed,
		float width
	) {
		if (!speedLineMappedData_) { return; }

		auto* cb = reinterpret_cast<SpeedLineCB*>(speedLineMappedData_);
		cb->direction = direction;
		cb->intensity = intensity;
		cb->time = time;
		cb->density = density;
		cb->speed = speed;
		cb->width = width;
		cb->padding = 0.0f;
	}

	void DirectXCommon::InitializeFixFPS() {
		//現在時間を記録する
		reference_ = std::chrono::steady_clock::now();
	}

	void DirectXCommon::UpdateFixFPS() {

		// 1/60秒ぴったりの時間
		const std::chrono::microseconds kMinTime(uint64_t(1000000.0f / 60.0f));
		// 1/60秒よりわずかに短い時間
		const std::chrono::microseconds kMinCheckTime(uint64_t(1000000.0f / 65.0f));

		//現在時間を取得する
		std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
		//前回記録からの経過時間を取得
		std::chrono::microseconds elapsed = std::chrono::duration_cast<std::chrono::microseconds>(now - reference_);
		// 1/60秒( よりわずかに短い時間 )経っていない場合
		if (elapsed < kMinCheckTime) {
			// 1/60秒経過するまで微小なスリープを繰り返す
			while (std::chrono::steady_clock::now() - reference_ < kMinTime) {
				//1マイクロ秒スリープ
				std::this_thread::sleep_for(std::chrono::microseconds(1));
			}
		}
		//現在の時間を記録する
		reference_ = std::chrono::steady_clock::now();

	}

	void DirectXCommon::PreDraw() {

		// =========================================
		// RenderTexture を描画先にする (9ページ)
		// =========================================
		// kRenderTextureRTVIndex は DirectXCommon.h で 2 に定義されている
		D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = rtvHandles_[kRenderTextureRTVIndex_];
		D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = dsvDescriptorHeap_->GetCPUDescriptorHandleForHeapStart();

		// RenderTarget / Depth をセット
		commandList_->OMSetRenderTargets(1, &rtvHandle, false, &dsvHandle);

		// =========================================
		// RenderTexture をクリア (今は赤で確認用)
		// =========================================
		float clearColor[4] = { 1.0f, 0.0f, 0.0f, 1.0f }; // 背景色：赤
		commandList_->ClearRenderTargetView(rtvHandle, clearColor, 0, nullptr);
		commandList_->ClearDepthStencilView(
			dsvHandle,
			D3D12_CLEAR_FLAG_DEPTH,
			1.0f,
			0,
			0,
			nullptr
		);

		// =========================================
		// ビューポート＆シザー設定
		// =========================================
		commandList_->RSSetViewports(1, &viewport_);
		commandList_->RSSetScissorRects(1, &scissorRect_);
	}

	void DirectXCommon::PostDraw() {
		HRESULT hr;

		// これから書き込むバックバッファのインデックスを取得    
		UINT backBufferIndex = swapChain_->GetCurrentBackBufferIndex();

		// 1. 描画コマンドの記録 (リソースバリア設定)
		barrier_.Transition.pResource = swapChainResources_[backBufferIndex].Get();
		barrier_.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
		barrier_.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
		commandList_->ResourceBarrier(1, &barrier_);

		// 2. コマンドリストの終了
		hr = commandList_->Close();
		assert(SUCCEEDED(hr));

		// 3. コマンドリストをキューに送信
		ID3D12CommandList* commandLists[] = { commandList_.Get() };
		commandQueue_->ExecuteCommandLists(1, commandLists);

		// 4. Present の呼び出し（フレームを表示）
		swapChain_->Present(1, 0);

		// 5. フェンスでGPU処理が終了するまで待機
		fenceValue_++;
		hr = commandQueue_->Signal(fence_.Get(), fenceValue_);
		assert(SUCCEEDED(hr));

		//FPS固定
		UpdateFixFPS();

		// GPUがコマンドリストの実行を終了するまで待つ
		if (fence_->GetCompletedValue() < fenceValue_) {
			hr = fence_->SetEventOnCompletion(fenceValue_, fenceEvent_);
			assert(SUCCEEDED(hr));
			WaitForSingleObject(fenceEvent_, INFINITE);
		}

		// 6. アロケータのリセット（GPU完了後に実行）
		hr = commandAllocator_->Reset();
		assert(SUCCEEDED(hr));

		// 7. コマンドリストのリセット（次のフレームの準備）
		hr = commandList_->Reset(commandAllocator_.Get(), nullptr);
		assert(SUCCEEDED(hr));
	}
}