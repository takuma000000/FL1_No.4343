#define NOMINMAX
#include "InstructionsScene.h"

#include "DeltaTimeManager.h"
#include "SpriteCommon.h"
#include "TextureManager.h"
#include "WindowsAPI.h"
#include <algorithm>
#include <cmath>

namespace {
	constexpr float kLoopSeconds = 3.15f;
	constexpr float kShotTime = 0.78f;
	constexpr float kImpactTime = 1.17f;
	constexpr float kBurstSeconds = 0.54f;
	constexpr float kRespawnTime = 2.43f;
	constexpr float kRespawnSeconds = 0.32f;
	constexpr float kTau = 6.2831853f;

	Vector2 VirusPosition(float time) {
		const float phase = time / kLoopSeconds * kTau;
		return { 900.0f + 34.0f * std::sin(phase), 372.0f + 25.0f * std::sin(phase * 2.0f) };
	}

	// 1280×720のパネル座標を画面に収め、画像の縦横比を保つ。
	void SetPose(TKM::Sprite& sprite, Vector2 position, Vector2 size, float opacity = 1.0f) {
		const float width = static_cast<float>(TKM::WindowsAPI::GetClientWidth());
		const float height = static_cast<float>(TKM::WindowsAPI::GetClientHeight());
		const float scale = std::min(width / 1280.0f, height / 720.0f);
		sprite.SetPosition({
			(width - 1280.0f * scale) * 0.5f + position.x * scale,
			(height - 720.0f * scale) * 0.5f + position.y * scale
		});
		sprite.SetSize({ size.x * scale, size.y * scale });
		sprite.SetColor({ 1.0f, 1.0f, 1.0f, opacity });
		sprite.Update();
	}
}

InstructionsScene::InstructionsScene(TKM::DirectXCommon* dxCommon) : dxCommon_(dxCommon) {}

void InstructionsScene::Initialize() {
	auto* spriteCommon = TKM::SpriteCommon::GetInstance();
	const auto initialize = [this, spriteCommon](TKM::Sprite& sprite, const char* texture) {
		sprite.SetEditorEnabled(false);
		sprite.Initialize(spriteCommon, dxCommon_, texture);
		sprite.SetAnchorPoint({ 0.5f, 0.5f });
		sprite.SetAutoAdjustTextureSize(false);
		// 表示サイズはアニメーションで変えるが、切り出しは毎回画像全体を使う。
		const auto& metadata = TKM::TextureManager::GetInstance()->GetMetadata(texture);
		sprite.SetTextureSize({ static_cast<float>(metadata.width), static_cast<float>(metadata.height) });
	};

	initialize(panel_, "./resources/texture/instructions/panel.png");
	initialize(player_, "./resources/texture/instructions/player.png");
	initialize(virus_, "./resources/texture/instructions/virus.png");
	initialize(shot_, "./resources/texture/instructions/shot.png");
	initialize(impact_, "./resources/texture/instructions/impact.png");
	UpdateSprites();
}

void InstructionsScene::Update() {
	const float deltaTime = TKM::DeltaTimeManager::GetInstance()->GetDeltaTime();
	if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
		time_ = std::fmod(time_ + deltaTime, kLoopSeconds);
	}
	UpdateSprites();
}

void InstructionsScene::UpdateSprites() {
	SetPose(panel_, { 640.0f, 360.0f }, { 1280.0f, 720.0f });

	// 発射直後の反動と、途切れない待機モーション。
	const float sinceShot = time_ - kShotTime;
	const float recoil = sinceShot >= 0.0f && sinceShot < 0.26f
		? std::sin(sinceShot / 0.26f * 3.14159265f) * 17.0f : 0.0f;
	const float phase = time_ / kLoopSeconds * kTau;
	const float bob = std::sin(phase) * 6.0f;
	SetPose(player_, { 373.0f - recoil, 376.0f + bob }, { 177.0f, 177.0f });

	const Vector2 hit = VirusPosition(kImpactTime);
	if (time_ < kImpactTime || time_ >= kRespawnTime) {
		const float respawn = time_ < kImpactTime ? 1.0f
			: std::clamp((time_ - kRespawnTime) / kRespawnSeconds, 0.0f, 1.0f);
		const float size = std::lerp(142.0f, 182.0f, respawn);
		virus_.SetRotation(std::sin(phase * 2.0f) * 0.18f);
		SetPose(virus_, VirusPosition(time_), { size, size }, respawn);
	}
	if (time_ >= kShotTime && time_ < kImpactTime) {
		const float progress = (time_ - kShotTime) / (kImpactTime - kShotTime);
		shot_.SetRotation(std::atan2(hit.y - 375.0f, hit.x - 475.0f));
		SetPose(shot_, { std::lerp(475.0f, hit.x, progress), std::lerp(375.0f, hit.y, progress) }, { 122.0f, 39.0f });
	}
	if (time_ >= kImpactTime && time_ < kImpactTime + kBurstSeconds) {
		const float progress = (time_ - kImpactTime) / kBurstSeconds;
		const float size = std::lerp(105.0f, 236.0f, progress);
		SetPose(impact_, hit, { size, size }, 1.0f - progress);
	}
}

void InstructionsScene::DrawSprite() {
	TKM::SpriteCommon::GetInstance()->DrawSetCommon();
	panel_.Draw();
	player_.Draw();
	if (time_ < kImpactTime || time_ >= kRespawnTime) { virus_.Draw(); }
	if (time_ >= kShotTime && time_ < kImpactTime) { shot_.Draw(); }
	if (time_ >= kImpactTime && time_ < kImpactTime + kBurstSeconds) { impact_.Draw(); }
}
