#include "GameUi.h"
#include "Input.h"
#include "Player.h"
#include "SpriteCommon.h"
#include "Camera.h"
#include "Enemy.h"
#include "EnemyManager.h"
#include "Model.h"
#include "WindowsAPI.h"
#include <algorithm>
#include <array>
#include <limits>

namespace {
	constexpr char kWhiteTexture[] = "resources/texture/others/white1x1.png";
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
	dxCommon_ = dxCommon;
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

	const std::string whiteTex = kWhiteTexture;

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

void GameUi::UpdateEnemyHpGauges(const EnemyManager* enemies, const TKM::Camera* camera) {
	visibleEnemyHpGaugeCount_ = 0;
	if (!enemies || !camera || !dxCommon_) {
		return;
	}

	const float screenWidth = static_cast<float>(TKM::WindowsAPI::GetClientWidth());
	const float screenHeight = static_cast<float>(TKM::WindowsAPI::GetClientHeight());
	constexpr float kHeight = 8.0f;
	constexpr float kBorder = 1.0f;
	constexpr float kHeadGap = 7.0f;

	for (const auto& enemy : enemies->GetEnemies()) {
		if (!enemy || !enemy->IsAlive() || enemy->GetCurrentHp() >= enemy->GetData().maxHp) {
			continue;
		}

		const auto* object = enemy->GetObject3d();
		const auto* model = object ? object->GetModel() : nullptr;
		if (!model || !model->HasLocalBounds()) {
			continue;
		}

		// モデルの8隅を投影して、回転・スケール込みの画面上の幅と上端を求める。
		const auto worldViewProjection = MyMath::Multiply(object->GetWorldMatrix(), camera->GetViewProjectionMatrix());
		const Vector3 center = model->GetLocalBoundsCenter();
		const Vector3 halfSize = model->GetLocalBoundsSize() * 0.5f;
		const float infinity = std::numeric_limits<float>::infinity();
		Vector2 min{ infinity, infinity };
		Vector2 max{ -infinity, -infinity };
		bool visible = true;
		for (int corner = 0; corner < 8; ++corner) {
			const Vector3 position{
				center.x + ((corner & 1) ? halfSize.x : -halfSize.x),
				center.y + ((corner & 2) ? halfSize.y : -halfSize.y),
				center.z + ((corner & 4) ? halfSize.z : -halfSize.z)
			};
			const auto& m = worldViewProjection.m;
			const float w = position.x * m[0][3] + position.y * m[1][3] + position.z * m[2][3] + m[3][3];
			if (w <= 0.0f) {
				visible = false;
				break;
			}
			const Vector3 ndc = MyMath::Transform(position, worldViewProjection);
			if (ndc.z < 0.0f || ndc.z > 1.0f) {
				visible = false;
				break;
			}
			const float x = (ndc.x * 0.5f + 0.5f) * screenWidth;
			const float y = (0.5f - ndc.y * 0.5f) * screenHeight;
			min.x = (std::min)(min.x, x);
			min.y = (std::min)(min.y, y);
			max.x = (std::max)(max.x, x);
			max.y = (std::max)(max.y, y);
		}
		if (!visible || max.x < 0.0f || min.x > screenWidth || max.y < 0.0f || min.y > screenHeight) {
			continue;
		}

		const float width = std::clamp(max.x - min.x, 32.0f, 96.0f);
		const Vector2 position{ (min.x + max.x - width) * 0.5f, min.y - kHeadGap - kHeight };
		if (position.y + kHeight <= 0.0f) {
			continue;
		}

		if (visibleEnemyHpGaugeCount_ == enemyHpGauges_.size()) {
			auto gauge = std::make_unique<EnemyHpGauge>();
			for (auto* sprite : { &gauge->border, &gauge->background, &gauge->fill }) {
				sprite->Initialize(TKM::SpriteCommon::GetInstance(), dxCommon_, kWhiteTexture);
				sprite->SetAutoAdjustTextureSize(false);
				sprite->SetAnchorPoint({ 0.0f, 0.0f });
			}
			gauge->border.SetColor({ 0.9f, 0.9f, 0.9f, 1.0f });
			gauge->background.SetColor({ 0.12f, 0.12f, 0.15f, 1.0f });
			enemyHpGauges_.push_back(std::move(gauge));
		}

		auto& gauge = *enemyHpGauges_[visibleEnemyHpGaugeCount_++];
		const Vector2 innerPosition{ position.x + kBorder, position.y + kBorder };
		const Vector2 innerSize{ width - kBorder * 2.0f, kHeight - kBorder * 2.0f };
		const float ratio = static_cast<float>(enemy->GetCurrentHp()) / enemy->GetData().maxHp;

		gauge.border.SetPosition(position);
		gauge.border.SetSize({ width, kHeight });
		gauge.background.SetPosition(innerPosition);
		gauge.background.SetSize(innerSize);
		gauge.fill.SetPosition(innerPosition);
		gauge.fill.SetSize({ innerSize.x * ratio, innerSize.y });
		gauge.fill.SetColor(enemy->GetCurrentHp() == 1
			? Vector4{ 1.0f, 0.08f, 0.10f, 1.0f }
			: Vector4{ 0.35f, 0.85f, 0.27f, 1.0f });

		gauge.border.Update();
		gauge.background.Update();
		gauge.fill.Update();
	}
}

void GameUi::DrawBack() {
	layout_.DrawBack();
}

void GameUi::DrawFront() {
	layout_.DrawFront();

	TKM::SpriteCommon::GetInstance()->DrawSetCommon();
	for (std::size_t i = 0; i < visibleEnemyHpGaugeCount_; ++i) {
		auto& gauge = *enemyHpGauges_[i];
		gauge.border.Draw();
		gauge.background.Draw();
		gauge.fill.Draw();
	}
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
	visibleEnemyHpGaugeCount_ = 0;
	enemyHpGauges_.clear();
	dxCommon_ = nullptr;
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