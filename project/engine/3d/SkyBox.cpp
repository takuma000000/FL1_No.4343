#include "SkyBox.h"
#include <cmath>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include "json.hpp"
#include <d3dx12.h>
#include <dxcapi.h> // DXC関連

#ifdef USE_IMGUI
#include "imgui.h"
#endif

namespace {
	void ValidateSkyboxSettings(const Vector3& scale, float speed, float speedLimit) {
		for (const float axis : { scale.x, scale.y, scale.z }) {
			if (!std::isfinite(axis) || axis < 10.0f || axis > 1000.0f) {
				throw std::runtime_error("Invalid skybox scale");
			}
		}
		if (!std::isfinite(speed) || std::abs(speed) > speedLimit) {
			throw std::runtime_error("Invalid skybox flow speed");
		}
	}
}

namespace TKM {
	void Skybox::Initialize(DirectXCommon* dxCommon, SrvManager* srvManager, const std::string& texturePath, bool animateFlow) {
		dxCommon_ = dxCommon;
		animateFlow_ = animateFlow;
		SetDefaultFlowSpeed(animateFlow_ ? kDefaultBloodFlowSpeed : kDefaultFlowSpeed);

		TextureManager::GetInstance()->LoadTexture(texturePath); // テクスチャ読み込み
		srvHandleGPU_ = TextureManager::GetInstance()->GetSrvHandleGPU(texturePath); // SRVハンドル取得

		// 定数バッファ
		constantBuffer_ = dxCommon_->CreateBufferResource(sizeof(TransformationMatrix));
		constantBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&mappedData_));
		// カメラ用リソース
		materialBuffer_ = dxCommon_->CreateBufferResource(sizeof(Material));
		materialBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&mappedMaterial_));

		*mappedMaterial_ = { { 1.0f, 1.0f, 1.0f, 1.0f }, 0.0f, animateFlow_ ? 1.0f : 0.0f, 0.0f, 0.0f, {}, 0.0f };

		CreateVertexBuffer(); // 頂点バッファ生成
		CreateRootSignature(); // RootSignature生成
		CreatePipelineState(); // PSO生成
	}


	void Skybox::CreateVertexBuffer() {
		// 1x1x1のキューブを構成する36頂点
		std::vector<Vertex> vertices = {
			// +Y面（上）
			{{-1,  1, -1}}, {{ 1,  1, -1}}, {{ 1,  1,  1}},
			{{-1,  1, -1}}, {{ 1,  1,  1}}, {{-1,  1,  1}},

			// -Y面（下）
			{{-1, -1, -1}}, {{ 1, -1,  1}}, {{ 1, -1, -1}},
			{{-1, -1, -1}}, {{-1, -1,  1}}, {{ 1, -1,  1}},

			// -X面（左）
			{{-1, -1, -1}}, {{-1,  1,  1}}, {{-1,  1, -1}},
			{{-1, -1, -1}}, {{-1, -1,  1}}, {{-1,  1,  1}},

			// +X面（右）
			{{ 1, -1, -1}}, {{ 1,  1, -1}}, {{ 1,  1,  1}},
			{{ 1, -1, -1}}, {{ 1,  1,  1}}, {{ 1, -1,  1}},

			// -Z面（奥）
			{{-1, -1, -1}}, {{ 1,  1, -1}}, {{ 1, -1, -1}},
			{{-1, -1, -1}}, {{-1,  1, -1}}, {{ 1,  1, -1}},

			// +Z面（手前）
			{{-1, -1,  1}}, {{ 1, -1,  1}}, {{ 1,  1,  1}},
			{{-1, -1,  1}}, {{ 1,  1,  1}}, {{-1,  1,  1}},
		};


		vertexCount_ = static_cast<UINT>(vertices.size()); // 頂点数
		size_t bufferSize = sizeof(Vertex) * vertexCount_; // バッファサイズ

		// 頂点バッファ生成
		vertexBuffer_ = dxCommon_->CreateBufferResource(bufferSize);

		// 書き込み
		void* mapped = nullptr;
		vertexBuffer_->Map(0, nullptr, &mapped);
		memcpy(mapped, vertices.data(), bufferSize);
		vertexBuffer_->Unmap(0, nullptr);

		// ビューの設定
		vertexBufferView_.BufferLocation = vertexBuffer_->GetGPUVirtualAddress();
		vertexBufferView_.SizeInBytes = static_cast<UINT>(bufferSize);
		vertexBufferView_.StrideInBytes = sizeof(Vertex);
	}

	void Skybox::CreateRootSignature() {
		// SRV用のディスクリプタレンジ
		D3D12_DESCRIPTOR_RANGE descRange{};
		descRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
		descRange.NumDescriptors = 1;
		descRange.BaseShaderRegister = 0;
		descRange.RegisterSpace = 0;
		descRange.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

		D3D12_ROOT_PARAMETER rootParams[3]{}; // ルートパラメータ3つ

		// b0: VP行列用CBV（VS用）
		rootParams[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
		rootParams[0].Descriptor.ShaderRegister = 0;
		rootParams[0].Descriptor.RegisterSpace = 0;
		rootParams[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

		// b0: Material (PS) ← これを追加！
		rootParams[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
		rootParams[1].Descriptor.ShaderRegister = 0;
		rootParams[1].Descriptor.RegisterSpace = 0;
		rootParams[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

		// t0: Cubemap用SRV（PS用）
		rootParams[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
		rootParams[2].DescriptorTable.NumDescriptorRanges = 1;
		rootParams[2].DescriptorTable.pDescriptorRanges = &descRange;
		rootParams[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

		// スタティックサンプラー
		D3D12_STATIC_SAMPLER_DESC samplerDesc{};
		samplerDesc.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
		samplerDesc.AddressU = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
		samplerDesc.AddressV = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
		samplerDesc.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
		samplerDesc.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
		samplerDesc.MaxAnisotropy = 1;
		samplerDesc.MaxLOD = D3D12_FLOAT32_MAX;
		samplerDesc.ShaderRegister = 0;
		samplerDesc.RegisterSpace = 0;
		samplerDesc.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

		// ルートシグネチャの生成
		D3D12_ROOT_SIGNATURE_DESC rootSigDesc{};
		rootSigDesc.NumParameters = _countof(rootParams);
		rootSigDesc.pParameters = rootParams;
		rootSigDesc.NumStaticSamplers = 1;
		rootSigDesc.pStaticSamplers = &samplerDesc;
		rootSigDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

		Microsoft::WRL::ComPtr<ID3DBlob> signatureBlob; // 署名
		Microsoft::WRL::ComPtr<ID3DBlob> errorBlob; // エラー
		HRESULT hr = D3D12SerializeRootSignature(&rootSigDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signatureBlob, &errorBlob);
		assert(SUCCEEDED(hr));

		hr = dxCommon_->GetDevice()->CreateRootSignature( // ルートシグネチャ生成
			0, signatureBlob->GetBufferPointer(), signatureBlob->GetBufferSize(), // バッファ情報
			IID_PPV_ARGS(&rootSignature_));
		assert(SUCCEEDED(hr));
	}


	void Skybox::CreatePipelineState() {
		HRESULT hr;

		Microsoft::WRL::ComPtr<ID3DBlob> errorBlob; // エラーブロブ

		Microsoft::WRL::ComPtr<IDxcBlob> vsBlob; // 頂点シェーダ
		vsBlob = dxCommon_->CompileShader(L"resources/shaders/SkyBox.VS.hlsl", L"vs_6_0"); // コンパイル
		Microsoft::WRL::ComPtr<IDxcBlob> psBlob; // ピクセルシェーダ
		psBlob = dxCommon_->CompileShader(L"resources/shaders/SkyBox.PS.hlsl", L"ps_6_0"); // コンパイル

		assert(vsBlob != nullptr);
		assert(psBlob != nullptr);

		D3D12_INPUT_ELEMENT_DESC inputLayout[] = { // 入力レイアウト
			{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,
			  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		};

		// グラフィックスパイプライン設定
		D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
		psoDesc.pRootSignature = rootSignature_.Get();
		psoDesc.VS = { vsBlob->GetBufferPointer(), vsBlob->GetBufferSize() };
		psoDesc.PS = { psBlob->GetBufferPointer(), psBlob->GetBufferSize() };
		psoDesc.InputLayout = { inputLayout, _countof(inputLayout) };
		psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
		psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
		psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);

		// Skybox用深度設定
		psoDesc.DepthStencilState.DepthEnable = true;
		psoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
		psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
		psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
		psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
		psoDesc.NumRenderTargets = 1;
		psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		psoDesc.SampleDesc.Count = 1;
		psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

		hr = dxCommon_->GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&pipelineState_));
		assert(SUCCEEDED(hr));
	}

	void Skybox::Draw() {
		if (!camera_) return;

		// コマンドリスト取得
		ID3D12GraphicsCommandList* cmdList = dxCommon_->GetCommandList();
		cmdList->SetPipelineState(pipelineState_.Get());
		cmdList->SetGraphicsRootSignature(rootSignature_.Get());
		cmdList->IASetVertexBuffers(0, 1, &vertexBufferView_);
		cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		// 回転はビュー行列から反映し、移動は下で視差として適用する。
		Matrix4x4 view = camera_->GetViewMatrix();
		view.m[3][0] = 0.0f;
		view.m[3][1] = 0.0f;
		view.m[3][2] = 0.0f;

		Matrix4x4 proj = camera_->GetProjectionMatrix(); // プロジェクション行列
		const auto& cameraWorld = camera_->GetWorldMatrix();
		const Vector3 position{ cameraWorld.m[3][0], cameraWorld.m[3][1], cameraWorld.m[3][2] };
		mappedMaterial_->cameraPosition_ = position;
		mappedMaterial_->neuralEnabled_ = neuralNetworkEnabled_ ? 1.0f : 0.0f;

		Vector3 offset{};
		if (cameraParallax_) {
			// 視差を滑らかに抑え、どの位置からも箱の内側を描画できるようにする。
			const float limit = 0.8f * (std::min)({ scale_.x, scale_.y, scale_.z });
			if (limit > 0.0f) {
				offset = position * (-limit / std::sqrt(limit * limit + position.lengthSquared()));
			}
		}
		const Matrix4x4 world = MyMath::MakeAffineMatrix(scale_, rotation_, offset);

		mappedData_->viewProjection_ = MyMath::Multiply(view, proj); // VP行列計算
		mappedData_->world_ = world; // ワールド行列セット

		// ルートパラメータ設定
		cmdList->SetGraphicsRootConstantBufferView(0, constantBuffer_->GetGPUVirtualAddress());
		cmdList->SetGraphicsRootConstantBufferView(1, materialBuffer_->GetGPUVirtualAddress());

		if (srvHandleGPU_.ptr != 0) { // SRVハンドルが有効な場合のみ設定
			cmdList->SetGraphicsRootDescriptorTable(2, srvHandleGPU_); // キューブマップSRV
		}

		cmdList->DrawInstanced(vertexCount_, 1, 0, 0); // 描画
	}

	void Skybox::UpdateRotation(float deltaTime) {
		constexpr float kPi = 3.14159265f;
		// 血流付きの場合は血管を固定し、光の位相だけを時間で進める。
		if (neuralNetworkEnabled_) {
			auto& phase = mappedMaterial_->neuralPhase_;
			phase = std::fmod(phase + 1.6f * deltaTime, 2.0f * kPi);
		}
		float& angle = animateFlow_ ? mappedMaterial_->flowPhase_ : rotation_.y;
		angle = std::fmod(angle + flowSpeed_ * (kPi / 180.0f) * deltaTime, 2.0f * kPi);
	}

	void Skybox::InitializeSettings(const std::string& path) {
		settingsPath_ = path;
		LoadSettings();
	}

	bool Skybox::LoadSettings() {
		try {
			if (!std::filesystem::exists(settingsPath_)) {
				settingsMessage_ = "保存ファイルがありません";
				return false;
			}

			std::ifstream file(settingsPath_);
			nlohmann::json data;
			file >> data;
			if (data.at("version") != 1) {
				throw std::runtime_error("Unsupported settings version");
			}

			const auto& axes = data.at("scale");
			if (!axes.is_array() || axes.size() != 3) {
				throw std::runtime_error("Expected three scale values");
			}
			const Vector3 scale{ axes.at(0).get<float>(), axes.at(1).get<float>(), axes.at(2).get<float>() };
			const float speed = data.at("flowSpeed").get<float>();

			// 両方を検証してから適用し、壊れた設定で現在値を部分更新しない。
			ValidateSkyboxSettings(scale, speed, GetFlowSpeedLimit());
			scale_ = scale;
			flowSpeed_ = speed;
			settingsMessage_ = "保存した設定を読み込みました";
			return true;
		} catch (const std::exception& error) {
			settingsMessage_ = std::string("読込失敗: ") + error.what();
			return false;
		}
	}

	void Skybox::SaveSettings() {
		try {
			ValidateSkyboxSettings(scale_, flowSpeed_, GetFlowSpeedLimit());
			const nlohmann::json data = {
				{ "version", 1 },
				{ "scale", { scale_.x, scale_.y, scale_.z } },
				{ "flowSpeed", flowSpeed_ }
			};

			const std::filesystem::path path(settingsPath_);
			std::filesystem::create_directories(path.parent_path());
			auto temporaryPath = path;
			temporaryPath += ".tmp";
			std::ofstream file(temporaryPath, std::ios::trunc);
			if (!file) { throw std::runtime_error("Cannot open temporary file"); }
			file << data.dump(4) << '\n';
			file.close();
			if (!file) { throw std::runtime_error("Failed to write settings"); }

			// 書き込み完了後だけ、以前の保存を置き換える。
			if (!MoveFileExW(temporaryPath.c_str(), path.c_str(),
				MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
				throw std::runtime_error("Cannot replace settings file: " + std::to_string(GetLastError()));
			}
			settingsMessage_ = "スカイボックス設定を保存しました";
		} catch (const std::exception& error) {
			settingsMessage_ = std::string("保存失敗: ") + error.what();
		}
	}

	void Skybox::ImGuiUpdate() {
#ifdef USE_IMGUI
		if (ImGui::Begin("スカイボックス")) {
			ImGui::DragFloat3("大きさ (X / Y / Z)", &scale_.x, 1.0f, 10.0f, 1000.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
			ImGui::SetItemTooltip("軸ごとの箱の大きさを調整します。GAMEでは大きくすると視差が小さくなります。");
			const float speedLimit = GetFlowSpeedLimit();
			ImGui::SliderFloat("流れる速さ", &flowSpeed_, -speedLimit, speedLimit, "%.1f 度/秒");
			if (ImGui::Button("初期値に戻す")) {
				scale_ = kDefaultScale;
				rotation_ = {};
				mappedMaterial_->flowPhase_ = 0.0f;
				flowSpeed_ = defaultFlowSpeed_;
				settingsMessage_.clear();
			}
			if (!settingsPath_.empty()) {
				ImGui::SameLine();
				if (ImGui::Button("保存")) { SaveSettings(); }
				ImGui::SameLine();
				if (ImGui::Button("保存した値に戻す")) { LoadSettings(); }
				if (!settingsMessage_.empty()) { ImGui::TextWrapped("%s", settingsMessage_.c_str()); }
			}
		}
		ImGui::End();
#endif
	}
	void Skybox::SetColor(const Vector4& color) {
		if (mappedMaterial_) {
			mappedMaterial_->color_ = color;
		}
	}
	Vector4 Skybox::GetColor() const {
		if (mappedMaterial_) {
			return mappedMaterial_->color_;
		}
		return { 1.0f, 1.0f, 1.0f, 1.0f };
	}
}