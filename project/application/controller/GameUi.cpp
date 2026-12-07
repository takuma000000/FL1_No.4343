#include "GameUi.h"
#include "Input.h"
#include "Player.h"
#include "SpriteCommon.h"
#include <algorithm>
#include <array>

namespace {
	struct KeyTextureBinding {
		unsigned char key;
		const char* texture;
	};

	// 各キーとレイアウト内のテクスチャパスの対応表
	constexpr std::array<KeyTextureBinding, 4> kKeyTextures = { {
		{ DIK_W, "input/keys_w.png" },
		{ DIK_A, "input/keys_a.png" },
		{ DIK_S, "input/keys_s.png" },
		{ DIK_D, "input/keys_d.png" },
	} };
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

	const std::string whiteTex = "resources/texture/others/white1x1.png";

	// --- HPバー（上段） ---
	hpGaugeBg_ = std::make_unique<TKM::Sprite>();
	hpGaugeBg_->Initialize(TKM::SpriteCommon::GetInstance(), dxCommon, whiteTex);
	hpGaugeBg_->SetAutoAdjustTextureSize(false);
	hpGaugeBg_->SetAnchorPoint({ 0.0f, 0.0f });
	hpGaugeBg_->SetPosition(hpGaugePos_);
	hpGaugeBg_->SetSize(hpGaugeSize_);
	hpGaugeBg_->SetColor({ 0.1f, 0.1f, 0.15f, 0.85f });

	hpGaugeBar_ = std::make_unique<TKM::Sprite>();
	hpGaugeBar_->Initialize(TKM::SpriteCommon::GetInstance(), dxCommon, whiteTex);
	hpGaugeBar_->SetAutoAdjustTextureSize(false);
	hpGaugeBar_->SetAnchorPoint({ 0.0f, 0.0f });
	hpGaugeBar_->SetPosition({ hpGaugePos_.x + 2.0f, hpGaugePos_.y + 2.0f });
	hpGaugeBar_->SetSize({ hpGaugeSize_.x - 4.0f, hpGaugeSize_.y - 4.0f });
	hpGaugeBar_->SetColor({ 0.2f, 0.9f, 0.3f, 1.0f });

	// --- 体温ゲージ（下段） ---
	tempGaugeBg_ = std::make_unique<TKM::Sprite>();
	tempGaugeBg_->Initialize(TKM::SpriteCommon::GetInstance(), dxCommon, whiteTex);
	tempGaugeBg_->SetAutoAdjustTextureSize(false);
	tempGaugeBg_->SetAnchorPoint({ 0.0f, 0.0f });
	tempGaugeBg_->SetPosition(gaugePos_);
	tempGaugeBg_->SetSize(gaugeSize_);
	tempGaugeBg_->SetColor({ 0.1f, 0.1f, 0.15f, 0.85f });

	tempGaugeBar_ = std::make_unique<TKM::Sprite>();
	tempGaugeBar_->Initialize(TKM::SpriteCommon::GetInstance(), dxCommon, whiteTex);
	tempGaugeBar_->SetAutoAdjustTextureSize(false);
	tempGaugeBar_->SetAnchorPoint({ 0.0f, 0.0f });
	tempGaugeBar_->SetPosition({ gaugePos_.x + 2.0f, gaugePos_.y + 2.0f });
	tempGaugeBar_->SetSize({ 0.0f, gaugeSize_.y - 4.0f });
	tempGaugeBar_->SetColor({ 0.2f, 0.85f, 0.4f, 1.0f });

	hpGaugeBg_->Update();
	hpGaugeBar_->Update();
	tempGaugeBg_->Update();
	tempGaugeBar_->Update();
}

void GameUi::Update() {
	UpdateKeyIndicators();
	layout_.Update();
	UpdateHpGauge();
	UpdateTempGauge();
}

void GameUi::DrawBack() {
	layout_.DrawBack();
}

void GameUi::DrawFront() {
	layout_.DrawFront();

	TKM::SpriteCommon::GetInstance()->DrawSetCommon();
	if (hpGaugeBg_) {
		hpGaugeBg_->Draw();
	}
	if (hpGaugeBar_) {
		hpGaugeBar_->Draw();
	}
	if (tempGaugeBg_) {
		tempGaugeBg_->Draw();
	}
	if (tempGaugeBar_) {
		tempGaugeBar_->Draw();
	}
}

void GameUi::Finalize() {
	hpGaugeBar_.reset();
	hpGaugeBg_.reset();
	tempGaugeBar_.reset();
	tempGaugeBg_.reset();
	player_ = nullptr;

	keyIndicators_.clear();
	layout_.Finalize();
}

void GameUi::UpdateKeyIndicators() {
	auto* input = TKM::Input::GetInstance();
	for (auto& indicator : keyIndicators_) {
		if (!indicator.sprite) {
			continue;
		}
		if (input && input->PushKey(indicator.key)) {
			indicator.sprite->SetColor({ 0.3f, 0.6f, 1.0f, 1.0f });
		}
		else {
			indicator.sprite->SetColor(indicator.normalColor);
		}
	}
}

void GameUi::UpdateHpGauge() {
	if (!player_ || !hpGaugeBg_ || !hpGaugeBar_) {
		return;
	}

	const float hpRatio = std::clamp<float>(player_->GetHpRatio(), 0.0f, 1.0f);
	const float maxBarWidth = hpGaugeSize_.x - 4.0f;

	hpGaugeBar_->SetSize({ maxBarWidth * hpRatio, hpGaugeSize_.y - 4.0f });

	if (hpRatio <= 0.25f) {
		hpGaugeBar_->SetColor({ 0.95f, 0.2f, 0.2f, 1.0f }); // 残りわずか（赤）
	}
	else if (hpRatio <= 0.5f) {
		hpGaugeBar_->SetColor({ 0.95f, 0.75f, 0.15f, 1.0f }); // 半分以下（黄）
	}
	else {
		hpGaugeBar_->SetColor({ 0.2f, 0.9f, 0.3f, 1.0f }); // 通常（緑）
	}

	hpGaugeBg_->Update();
	hpGaugeBar_->Update();
}

void GameUi::UpdateTempGauge() {
	if (!player_ || !tempGaugeBg_ || !tempGaugeBar_) {
		return;
	}

	const float ratio = std::clamp<float>(player_->GetMoveGaugeRatio(), 0.0f, 1.0f);
	const float maxBarWidth = gaugeSize_.x - 4.0f;

	tempGaugeBar_->SetSize({ maxBarWidth * ratio, gaugeSize_.y - 4.0f });

	const float bodyTemp = player_->GetBodyTemperature();
	if (bodyTemp >= 40.8f) {
		tempGaugeBar_->SetColor({ 1.0f, 0.2f, 0.2f, 1.0f }); // 危険（赤）
	}
	else if (bodyTemp >= 38.5f) {
		tempGaugeBar_->SetColor({ 1.0f, 0.6f, 0.1f, 1.0f }); // 注意（オレンジ）
	}
	else {
		tempGaugeBar_->SetColor({ 0.2f, 0.85f, 0.4f, 1.0f }); // 平熱付近（緑）
	}

	tempGaugeBg_->Update();
	tempGaugeBar_->Update();
}