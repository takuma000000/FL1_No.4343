#include "GameUi.h"

#include "Input.h"

namespace {
	struct KeyTexture {
		const char* texture;
		unsigned char key;
	};

	constexpr KeyTexture kKeyTextures[] = {
		{ "input/keys_w.png", DIK_W },
		{ "input/keys_a.png", DIK_A },
		{ "input/keys_s.png", DIK_S },
		{ "input/keys_d.png", DIK_D },
	};
}

void GameUi::Initialize(TKM::DirectXCommon* dxCommon) {
	layout_.Initialize(dxCommon, "GAME");

	for (auto* sprite : layout_.GetSpritesInDrawOrder()) {
		const auto& texture = layout_.GetTexturePath(sprite);
		for (const auto& binding : kKeyTextures) {
			if (texture == binding.texture) {
				keyIndicators_.push_back({ sprite, binding.key, sprite->GetColor() });
				break;
			}
		}
	}
}

void GameUi::Update() {
	UpdateKeyIndicators();
	layout_.Update();
}

void GameUi::UpdateKeyIndicators() {
	auto* input = TKM::Input::GetInstance();
	for (const auto& indicator : keyIndicators_) {
		const Vector4 pressedColor{ 0.2f, 0.55f, 1.0f, indicator.normalColor.w };
		indicator.sprite->SetColor(input->PushKey(indicator.key) ? pressedColor : indicator.normalColor);
	}
}

void GameUi::DrawBack() {
	layout_.DrawBack();
}

void GameUi::DrawFront() {
	layout_.DrawFront();
}

void GameUi::Finalize() {
	keyIndicators_.clear();
	layout_.Finalize();
}
