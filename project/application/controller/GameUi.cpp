#include "GameUi.h"

#include "Input.h"
#include "Player.h"
#include "SpriteCommon.h"
#include "TextureManager.h"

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

	// 体温ゲージ背景枠の作成
	tempGaugeBg_ = std::make_unique<TKM::Sprite>();
	tempGaugeBg_->Initialize(TKM::SpriteCommon::GetInstance(), dxCommon, "resources/texture/others/white1x1.png");
	tempGaugeBg_->SetAutoAdjustTextureSize(false);
	tempGaugeBg_->SetAnchorPoint({ 0.0f, 0.0f });
	tempGaugeBg_->SetPosition(gaugePos_);
	tempGaugeBg_->SetSize(gaugeSize_);
	tempGaugeBg_->SetColor({ 0.1f, 0.1f, 0.15f, 0.8f }); // 半透明の暗い背景

	// 体温ゲージ中身バーの作成（背景より上下左右2pxずつ内側に配置）
	tempGaugeBar_ = std::make_unique<TKM::Sprite>();
	tempGaugeBar_->Initialize(TKM::SpriteCommon::GetInstance(), dxCommon, "resources/texture/others/white1x1.png");
	tempGaugeBar_->SetAutoAdjustTextureSize(false);
	tempGaugeBar_->SetAnchorPoint({ 0.0f, 0.0f });
	tempGaugeBar_->SetPosition({ gaugePos_.x + 2.0f, gaugePos_.y + 2.0f });
	tempGaugeBar_->SetSize({ 0.0f, gaugeSize_.y - 4.0f });
	tempGaugeBar_->SetColor({ 0.2f, 0.85f, 0.4f, 1.0f }); // 初期は緑
}

void GameUi::Update() {
	UpdateKeyIndicators();
	layout_.Update();
	UpdateTempGauge();
}

void GameUi::UpdateKeyIndicators() {
	auto* input = TKM::Input::GetInstance();
	for (const auto& indicator : keyIndicators_) {
		// 押下色に切り替えても、UIエディタで設定した透明度を引き継ぐ。
		const Vector4 pressedColor{ 0.2f, 0.55f, 1.0f, indicator.normalColor.w };
		indicator.sprite->SetColor(input->PushKey(indicator.key) ? pressedColor : indicator.normalColor);
	}
}

void GameUi::UpdateTempGauge() {
	if (!player_ || !tempGaugeBg_ || !tempGaugeBar_) {
		return;
	}

	// Playerから現在の割合（0.0f ～ 1.0f）と体温（36.0℃ ～ 42.0℃）を取得
	const float ratio = player_->GetMoveGaugeRatio();
	const float bodyTemp = player_->GetBodyTemperature();
	const float maxBarWidth = gaugeSize_.x - 4.0f;

	// 体温の割合に合わせてバーの横幅を更新
	tempGaugeBar_->SetSize({ maxBarWidth * ratio, gaugeSize_.y - 4.0f });

	// 体温に応じた色変化
	if (!player_->IsTempChangeEnabled()) {
		tempGaugeBar_->SetColor({ 0.5f, 0.5f, 0.5f, 0.7f }); // 変化OFF時はグレー
	}
	else if (bodyTemp >= 40.8f) {
		tempGaugeBar_->SetColor({ 1.0f, 0.2f, 0.2f, 1.0f }); // 危険（赤）
	}
	else if (bodyTemp >= 38.5f) {
		tempGaugeBar_->SetColor({ 1.0f, 0.6f, 0.1f, 1.0f }); // 警戒（オレンジ）
	}
	else {
		tempGaugeBar_->SetColor({ 0.2f, 0.85f, 0.4f, 1.0f }); // 安全（緑）
	}

	tempGaugeBg_->Update();
	tempGaugeBar_->Update();
}

void GameUi::DrawBack() {
	layout_.DrawBack();
}

void GameUi::DrawFront() {
	layout_.DrawFront();

	// 2Dスプライト共通描画設定のうえ、体温ゲージを描画
	TKM::SpriteCommon::GetInstance()->DrawSetCommon();
	if (tempGaugeBg_) {
		tempGaugeBg_->Draw();
	}
	if (tempGaugeBar_) {
		tempGaugeBar_->Draw();
	}
}

void GameUi::Finalize() {
	// スプライト本体を解放する前に参照を破棄する。
	tempGaugeBar_.reset();
	tempGaugeBg_.reset();
	player_ = nullptr;

	keyIndicators_.clear();
	layout_.Finalize();
}