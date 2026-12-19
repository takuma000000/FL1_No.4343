#include "TextureManager.h"
#include "DirectXCommon.h"
#include "StringUtility.h"
#include "SrvManager.h"

#include <format>

using namespace StringUtility;

namespace TKM {
	TextureManager* TextureManager::instance = nullptr;
	//ImGuiで0番を使用するため、1番から使用
	uint32_t TextureManager::kSRVIndexTop = 1;

	void TextureManager::Initialize(TKM::DirectXCommon* dxCommon, TKM::SrvManager* srvManager) {
		dxCommon_ = dxCommon;
		srvManager_ = srvManager;

		//SRVの数と同数
		textureDatas_.reserve(TKM::SrvManager::kMaxSRVCount);
	}

	void TextureManager::LoadTexture(const std::string& filePath) {
		const bool loaded = TryLoadTexture(filePath);
		assert(loaded);
		(void)loaded;
	}

	bool TextureManager::TryLoadTexture(const std::string& filePath) {

		// 既に読み込み済みならスキップ
		if (textureDatas_.contains(filePath)) {
			return true;
		}

		// テクスチャ上限チェック
		if (!srvManager_->Available()) {
			OutputDebugStringW(std::format(L"TextureManager: SRV capacity exhausted: {}\n", ConvertString(filePath)).c_str());
			return false;
		}

		DirectX::ScratchImage mipImages{};
		return DecodeTexture(filePath, mipImages) && RegisterPreparedTexture(filePath, mipImages);
	}

	bool TextureManager::DecodeTexture(const std::string& filePath, DirectX::ScratchImage& mipImages) {
		// 画像読み込み
		DirectX::ScratchImage image{};
		std::wstring filePathW = ConvertString(filePath);
		const auto reportFailure = [&filePathW](const wchar_t* operation, HRESULT result) {
			OutputDebugStringW(std::format(L"TextureManager: {} failed (HRESULT 0x{:08X}): {}\n",
				operation, static_cast<unsigned int>(result), filePathW).c_str());
		};
		HRESULT hr = S_FALSE;

		// 拡張子がDDSかで分岐
		if (filePath.ends_with(".dds")) { // DDSファイル
			hr = DirectX::LoadFromDDSFile(filePathW.c_str(), DirectX::DDS_FLAGS_NONE, nullptr, image);
		} else { // WIC対応ファイル
			hr = DirectX::LoadFromWICFile(filePathW.c_str(), DirectX::WIC_FLAGS_FORCE_SRGB, nullptr, image);
		}
		if (FAILED(hr)) {
			reportFailure(L"Image load", hr);
			return false;
		}

		// MipMap生成用

		// 圧縮フォーマットなら一旦解凍
		if (DirectX::IsCompressed(image.GetMetadata().format)) { // 圧縮フォーマット
			DirectX::ScratchImage decompressed{}; // 解凍後画像

			// 解凍
			hr = DirectX::Decompress(
				image.GetImages(),
				image.GetImageCount(),
				image.GetMetadata(),
				DXGI_FORMAT_R8G8B8A8_UNORM,
				decompressed);
			if (FAILED(hr)) {
				reportFailure(L"Decompress", hr);
				return false;
			}

			// MipMap生成
			hr = DirectX::GenerateMipMaps(
				decompressed.GetImages(),
				decompressed.GetImageCount(),
				decompressed.GetMetadata(),
				DirectX::TEX_FILTER_SRGB,
				0,
				mipImages);
		} else { // 非圧縮フォーマット
			// 非圧縮ならそのまま
			hr = DirectX::GenerateMipMaps(
				image.GetImages(),
				image.GetImageCount(),
				image.GetMetadata(),
				DirectX::TEX_FILTER_SRGB,
				0,
				mipImages);
		}
		if (FAILED(hr)) {
			reportFailure(L"GenerateMipMaps", hr);
			return false;
		}

		return true;
	}

	bool TextureManager::RegisterPreparedTexture(const std::string& filePath, const DirectX::ScratchImage& mipImages) {
		if (textureDatas_.contains(filePath)) { return true; }
		if (!mipImages.GetImageCount() || !srvManager_->Available()) { return false; }

		// テクスチャ情報作成
		TextureData textureData{};

		// メタデータ取得
		textureData.metadata_ = mipImages.GetMetadata();
		textureData.resource_ = dxCommon_->CreateTextureResource(textureData.metadata_);
		textureData.srvIndex_ = srvManager_->Allocate();
		textureData.srvHnadleCPU_ = srvManager_->GetCPUDescriptorHandle(textureData.srvIndex_);
		textureData.srvHnadleGPU_ = srvManager_->GetGPUDescriptorHandle(textureData.srvIndex_);

		// SRV設定
		D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
		srvDesc.Format = textureData.metadata_.format;
		srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;

		if (textureData.metadata_.IsCubemap()) { // キューブマップ
			srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
			srvDesc.TextureCube.MostDetailedMip = 0;
			srvDesc.TextureCube.MipLevels = UINT_MAX;
			srvDesc.TextureCube.ResourceMinLODClamp = 0.0f;
		} else { // 2Dテクスチャ
			srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
			srvDesc.Texture2D.MipLevels = UINT(textureData.metadata_.mipLevels);
		}

		// SRV生成
		dxCommon_->GetDevice()->CreateShaderResourceView(textureData.resource_.Get(), &srvDesc, textureData.srvHnadleCPU_);
		// テクスチャデータ転送
		textureData.intermediateResource_ = dxCommon_->UploadTextureData(textureData.resource_.Get(), mipImages);

		// 登録
		textureDatas_.emplace(filePath, std::move(textureData));
		return true;
	}

	ID3D12Resource* TextureManager::FindTextureResource(const std::string& filePath) const {
		const auto entry = textureDatas_.find(filePath);
		return entry == textureDatas_.end() ? nullptr : entry->second.resource_.Get();
	}

	uint32_t TextureManager::GetTextureIndexByFilePath(const std::string& filePath) {
		// 未読み込みの場合は指定されたパスから自動で読み込む
		LoadTexture(filePath);
		return textureDatas_.at(filePath).srvIndex_;
	}

	D3D12_GPU_DESCRIPTOR_HANDLE TextureManager::GetSrvHandleGPU(const std::string& filePath) {
		// 未読み込みの場合は指定されたパスから自動で読み込む
		LoadTexture(filePath);
		return textureDatas_.at(filePath).srvHnadleGPU_;
	}

	const DirectX::TexMetadata& TextureManager::GetMetadata(const std::string& filePath) {
		// 未読み込みの場合は指定されたパスから自動で読み込む
		LoadTexture(filePath);
		return textureDatas_.at(filePath).metadata_;
	}

	TextureManager* TextureManager::GetInstance() {
		static TextureManager instance_;
		return &instance_;
	}

	void TextureManager::Finalize() {

	}
}
