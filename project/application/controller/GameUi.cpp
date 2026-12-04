#include "GameUi.h"

#include "Input.h"

namespace {
	struct KeyTexture {
		const char* texture;
		unsigned char key;
	};

	// UIエディタの配置データに保存される相対パスと、対応するキー。
	constexpr KeyTexture kKeyTextures[] = {
		{ "input/keys_w.png", DIK_W },
		{ "input/keys_a.png", DIK_A },
		{ "input/keys_s.png", DIK_S },
		{ "input/keys_d.png", DIK_D },
	};
}

void GameUi::Initialize(TKM::DirectXCommon* dxCommon) {
	layout_.Initialize(dxCommon, "GAME");

	// キー表示の参照と通常色を初期化時に控えておく。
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
		// 押下色に切り替えても、UIエディタで設定した透明度を引き継ぐ。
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
	// スプライト本体を解放する前に参照を破棄する。
	keyIndicators_.clear();
	layout_.Finalize();
}
