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
#include <cmath>
#include <limits>

namespace {
	constexpr Vector2 kThermometerPosition{ 40.0f, 68.0f };
	constexpr float kTemperatureTrackStart = 18.0f;
	constexpr float kTemperatureTrackWidth = 204.0f;
	constexpr Vector2 kTemperatureGlyphSize{ 36.0f, 64.0f };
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

	InitializeThermometer();
	hpGaugeBg_->Update();
	hpGaugeBar_->Update();
}

void GameUi::InitializeThermometer() {
	const auto makeSprite = [this](const char* texture, const Vector2& sourceSize) {
		auto sprite = std::make_unique<TKM::Sprite>();
		sprite->SetEditorEnabled(false);
		sprite->Initialize(TKM::SpriteCommon::GetInstance(), dxCommon_, texture);
		sprite->SetAutoAdjustTextureSize(false);
		sprite->SetTextureSize(sourceSize);
		sprite->SetAnchorPoint({ 0.0f, 0.0f });
		return sprite;
	};

	thermometerFace_ = makeSprite("resources/texture/hud/thermometer.png", { 480.0f, 124.0f });
	thermometerFace_->SetPosition(kThermometerPosition);
	thermometerFace_->SetSize({ 240.0f, 62.0f });
	thermometerFace_->Update();

	// 文字盤の外側に8pxずつ広がる警告の光を重ねる。
	thermometerWarning_ = makeSprite("resources/texture/hud/thermometerWarning.png", { 512.0f, 156.0f });
	thermometerWarning_->SetPosition({ kThermometerPosition.x - 8.0f, kThermometerPosition.y - 8.0f });
	thermometerWarning_->SetSize({ 256.0f, 78.0f });

	thermometerFill_ = makeSprite(kWhiteTexture, { 1.0f, 1.0f });
	thermometerFill_->SetPosition({ kThermometerPosition.x + kTemperatureTrackStart, kThermometerPosition.y + 26.0f });
	thermometerMarker_ = makeSprite(kWhiteTexture, { 1.0f, 1.0f });
	thermometerMarker_->SetSize({ 2.0f, 9.0f });

	constexpr float digitOffsets[]{ 164.0f, 178.0f, 197.0f };
	for (std::size_t i = 0; i < thermometerDigits_.size(); ++i) {
		auto& digit = thermometerDigits_[i];
		digit = makeSprite("resources/texture/hud/thermometerDigits.png", kTemperatureGlyphSize);
		digit->SetPosition({ kThermometerPosition.x + digitOffsets[i], kThermometerPosition.y + 2.0f });
		digit->SetSize({ 14.0f, 22.0f });
	}
	UpdateTempGauge();
}

void GameUi::SetPlayer(const Player* player) {
	player_ = player;
	UpdateTempGauge();
}

void GameUi::Update(float deltaTime) {
	UpdateKeyIndicators();
	layout_.Update();
	UpdateHpGauge();
	UpdateTempGauge(deltaTime);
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
	if (thermometerFace_) {
		if (showThermometerWarning_) {
			thermometerWarning_->Draw();
		}
		thermometerFace_->Draw();
		thermometerFill_->Draw();
		thermometerMarker_->Draw();
		for (auto& digit : thermometerDigits_) {
			digit->Draw();
		}
	}
}

void GameUi::Finalize() {
	visibleEnemyHpGaugeCount_ = 0;
	enemyHpGauges_.clear();
	dxCommon_ = nullptr;
	hpGaugeBar_.reset();
	hpGaugeBg_.reset();
	thermometerFill_.reset();
	thermometerMarker_.reset();
	thermometerFace_.reset();
	thermometerWarning_.reset();
	thermometerWarningTime_ = 0.0f;
	showThermometerWarning_ = false;
	for (auto& digit : thermometerDigits_) {
		digit.reset();
	}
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

void GameUi::UpdateTempGauge(float deltaTime) {
	if (!thermometerFace_) {
		return;
	}

	const float ratio = player_ ? std::clamp(player_->GetMoveGaugeRatio(), 0.0f, 1.0f) : 0.0f;
	const float bodyTemp = player_ ? player_->GetBodyTemperature() : 36.0f;
	const float width = kTemperatureTrackWidth * ratio;
	showThermometerWarning_ = bodyTemp >= 40.8f;
	if (showThermometerWarning_) {
		constexpr float kPulsePeriod = 1.3f;
		constexpr float kTwoPi = 6.2831853f;
		thermometerWarningTime_ = std::fmod(thermometerWarningTime_ + deltaTime, kPulsePeriod);
		const float pulse = 0.5f + 0.5f * std::cos(kTwoPi * thermometerWarningTime_ / kPulsePeriod);
		thermometerWarning_->SetColor({ 1.0f, 0.16f, 0.24f, 0.55f + 0.45f * pulse });
		thermometerWarning_->Update();
	} else {
		thermometerWarningTime_ = 0.0f;
	}
	const Vector4 color = showThermometerWarning_ ? Vector4{ 1.0f, 0.27f, 0.32f, 1.0f }
		: bodyTemp >= 38.5f ? Vector4{ 1.0f, 0.65f, 0.19f, 1.0f }
		: Vector4{ 0.28f, 0.78f, 0.97f, 1.0f };

	thermometerFill_->SetSize({ width, 4.0f });
	thermometerFill_->SetColor(color);
	thermometerFill_->Update();
	thermometerMarker_->SetPosition({
		kThermometerPosition.x + kTemperatureTrackStart + width - 1.0f,
		kThermometerPosition.y + 23.5f
	});
	thermometerMarker_->SetColor({ 0.9f, 0.96f, 1.0f, 1.0f });
	thermometerMarker_->Update();

	const int tenths = static_cast<int>(std::lround(bodyTemp * 10.0f));
	const int digits[]{ tenths / 100, (tenths / 10) % 10, tenths % 10 };
	for (std::size_t i = 0; i < thermometerDigits_.size(); ++i) {
		auto& digit = *thermometerDigits_[i];
		digit.SetTextureLeftTop({ static_cast<float>(digits[i]) * kTemperatureGlyphSize.x, 0.0f });
		digit.SetColor({ 0.91f, 0.95f, 0.98f, 1.0f });
		digit.Update();
	}
}
