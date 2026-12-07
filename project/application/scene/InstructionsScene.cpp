#define NOMINMAX
#include "InstructionsScene.h"

#include "DeltaTimeManager.h"
#include "SpriteCommon.h"
#include "TextureManager.h"
#include "WindowsAPI.h"
#include <algorithm>
#include <cmath>

#ifdef USE_IMGUI
#include "imgui.h"
#include "DebugGameView.h"
#endif

namespace {
	constexpr Vector2 kPanelSize{ 1280.0f, 720.0f };
	// panel.pngの透過余白を除いた、角丸枠の画像内範囲。
	constexpr Vector2 kFrameOrigin{ 112.0f, 81.0f };
	constexpr Vector2 kFrameSize{ 1057.0f, 551.0f };
	constexpr Vector2 kFrameCenter{
		kFrameOrigin.x + kFrameSize.x * 0.5f, kFrameOrigin.y + kFrameSize.y * 0.5f
	};

	// 初期配置の中心と画像全体の中心との差を両側の余白に見込む。
	const Vector2 kFrameCanvasSize{
		kPanelSize.x - 2.0f * std::abs(kFrameCenter.x - kPanelSize.x * 0.5f),
		kPanelSize.y - 2.0f * std::abs(kFrameCenter.y - kPanelSize.y * 0.5f)
	};

	Vector2 RotatedFrameSize(float rotation) {
		const float cosine = std::abs(std::cos(rotation));
		const float sine = std::abs(std::sin(rotation));
		return { kFrameSize.x * cosine + kFrameSize.y * sine, kFrameSize.x * sine + kFrameSize.y * cosine };
	}

	Vector2 Rotate(Vector2 offset, float angle) {
		const float cosine = std::cos(angle);
		const float sine = std::sin(angle);
		return { offset.x * cosine - offset.y * sine, offset.x * sine + offset.y * cosine };
	}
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

}

InstructionsScene::InstructionsScene(TKM::DirectXCommon* dxCommon) : dxCommon_(dxCommon) {}

void InstructionAnimation::Initialize(TKM::DirectXCommon* dxCommon) {
	const auto initialize = [dxCommon](TKM::Sprite& sprite, const char* texture) {
		sprite.SetEditorEnabled(false);
		sprite.Initialize(TKM::SpriteCommon::GetInstance(), dxCommon, texture);
		sprite.SetAnchorPoint({ 0.5f, 0.5f });
		sprite.SetAutoAdjustTextureSize(false);
		const auto& metadata = TKM::TextureManager::GetInstance()->GetMetadata(texture);
		sprite.SetTextureSize({ static_cast<float>(metadata.width), static_cast<float>(metadata.height) });
	};

	initialize(player_, "./resources/texture/instructions/player.png");
	initialize(virus_, "./resources/texture/instructions/virus.png");
	initialize(shot_, "./resources/texture/instructions/shot.png");
	initialize(impact_, "./resources/texture/instructions/impact.png");
	time_ = 0.0f;
}

void InstructionAnimation::Advance(float deltaTime) {
	if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
		time_ = std::fmod(time_ + deltaTime, kLoopSeconds);
	}
}

void InstructionsScene::Initialize() {
	panel_.SetEditorEnabled(false);
	panel_.Initialize(TKM::SpriteCommon::GetInstance(), dxCommon_, "./resources/texture/instructions/panel.png");
	panel_.SetAnchorPoint({ 0.5f, 0.5f });
	panel_.SetAutoAdjustTextureSize(false);
	panel_.SetTextureLeftTop(kFrameOrigin);
	panel_.SetTextureSize(kFrameSize);
	animation_.Initialize(dxCommon_);
	UpdateSprites(false);
}

void InstructionsScene::Update() {
	animation_.Advance(TKM::DeltaTimeManager::GetInstance()->GetDeltaTime());
	ImGuiLayout();
	UpdateSprites(true);
}

void InstructionsScene::ImGuiLayout() {
#ifdef USE_IMGUI
	if (ImGui::Begin("説明パネル調整")) {
		ImGui::SliderFloat("拡大率", &panelScale_, 0.2f, GetMaxPanelScale(), "%.2f", ImGuiSliderFlags_AlwaysClamp);
		const auto margin = GetPanelMargins();
		ImGui::SliderFloat("左右", &panelOffset_.x, -margin.x, margin.x, "%.0f", ImGuiSliderFlags_AlwaysClamp);
		ImGui::SliderFloat("上下", &panelOffset_.y, -margin.y, margin.y, "%.0f", ImGuiSliderFlags_AlwaysClamp);
		if (ImGui::Button("初期配置に戻す")) {
			panelOffset_ = {};
			panelScale_ = 1.0f;
			panelRotation_ = 0.0f;
			panelGizmo_.Clear();
		}
	}
	ImGui::End();
#endif
}

float InstructionsScene::GetMaxPanelScale() const {
	const auto bounds = RotatedFrameSize(panelRotation_);
	return std::min({ 1.0f, kFrameCanvasSize.x / bounds.x, kFrameCanvasSize.y / bounds.y });
}

Vector2 InstructionsScene::GetPanelMargins() const {
	const auto bounds = RotatedFrameSize(panelRotation_);
	return {
		std::max(0.0f, (kFrameCanvasSize.x - panelScale_ * bounds.x) * 0.5f),
		std::max(0.0f, (kFrameCanvasSize.y - panelScale_ * bounds.y) * 0.5f)
	};
}

void InstructionsScene::EditPanelWithMouse(float fit, Vector2 screenCenter) {
#ifdef USE_IMGUI
	if (TKM::DebugGameView::CanUseMouse() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)
		&& !(panelSelected_ && panelGizmo_.IsMouseOverHandle(&panel_))) {
		panelSelected_ = panelGizmo_.IsMouseOver(&panel_);
	}
	panelGizmo_.Update(panelSelected_ ? &panel_ : nullptr);
	if (panelSelected_) {
		panelScale_ = std::clamp(panel_.GetSize().x / (fit * kFrameSize.x), 0.2f, 1.0f);
		panelRotation_ = panel_.GetRotation();
		const auto& position = panel_.GetPosition();
		panelOffset_ = { (position.x - screenCenter.x) / fit, (position.y - screenCenter.y) / fit };
	}
#else
	(void)fit;
	(void)screenCenter;
#endif
}

void InstructionsScene::UpdateSprites(bool allowMouseEditing) {
	const float width = static_cast<float>(TKM::WindowsAPI::GetClientWidth());
	const float height = static_cast<float>(TKM::WindowsAPI::GetClientHeight());
	const float fit = std::min(width / kPanelSize.x, height / kPanelSize.y);
	if (fit <= 0.0f) { return; }

	const Vector2 screenCenter{
		width * 0.5f + (kFrameCenter.x - kPanelSize.x * 0.5f) * fit,
		height * 0.5f + (kFrameCenter.y - kPanelSize.y * 0.5f) * fit
	};
	const auto updatePanelTransform = [&]() {
		panelScale_ = std::min(panelScale_, GetMaxPanelScale());
		const auto margin = GetPanelMargins();
		panelOffset_.x = std::clamp(panelOffset_.x, -margin.x, margin.x);
		panelOffset_.y = std::clamp(panelOffset_.y, -margin.y, margin.y);
		panel_.SetPosition({ screenCenter.x + panelOffset_.x * fit, screenCenter.y + panelOffset_.y * fit });
		panel_.SetSize({ kFrameSize.x * fit * panelScale_, kFrameSize.y * fit * panelScale_ });
		panel_.SetRotation(panelRotation_);
	};
	updatePanelTransform();
	if (allowMouseEditing) {
		EditPanelWithMouse(fit, screenCenter);
		updatePanelTransform();
	}
	panel_.Update();
	if (allowMouseEditing && panelSelected_) { panelGizmo_.Draw(panel_); }

	animation_.SetPose(panel_.GetPosition(), fit * panelScale_, panelRotation_);
}

void InstructionAnimation::SetPose(Vector2 center, float scale, float rotation) {
	// 枠を基準に、アニメーションの位置・大きさ・角度をまとめて変換する。
	const auto setPose = [center, scale, rotation](TKM::Sprite& sprite, Vector2 position, Vector2 size,
		float opacity = 1.0f, float localRotation = 0.0f) {
		const auto offset = Rotate({ position.x - kFrameCenter.x, position.y - kFrameCenter.y }, rotation);
		sprite.SetPosition({ center.x + offset.x * scale, center.y + offset.y * scale });
		sprite.SetSize({ size.x * scale, size.y * scale });
		sprite.SetRotation(rotation + localRotation);
		sprite.SetColor({ 1.0f, 1.0f, 1.0f, opacity });
		sprite.Update();
	};

	// 発射直後の反動と、途切れない待機モーション。
	const float sinceShot = time_ - kShotTime;
	const float recoil = sinceShot >= 0.0f && sinceShot < 0.26f
		? std::sin(sinceShot / 0.26f * 3.14159265f) * 17.0f : 0.0f;
	const float phase = time_ / kLoopSeconds * kTau;
	const float bob = std::sin(phase) * 6.0f;
	setPose(player_, { 373.0f - recoil, 376.0f + bob }, { 177.0f, 177.0f });

	const Vector2 hit = VirusPosition(kImpactTime);
	if (time_ < kImpactTime || time_ >= kRespawnTime) {
		const float respawn = time_ < kImpactTime ? 1.0f
			: std::clamp((time_ - kRespawnTime) / kRespawnSeconds, 0.0f, 1.0f);
		const float size = std::lerp(142.0f, 182.0f, respawn);
		setPose(virus_, VirusPosition(time_), { size, size }, respawn, std::sin(phase * 2.0f) * 0.18f);
	}
	if (time_ >= kShotTime && time_ < kImpactTime) {
		const float progress = (time_ - kShotTime) / (kImpactTime - kShotTime);
		const float angle = std::atan2(hit.y - 375.0f, hit.x - 475.0f);
		setPose(shot_, { std::lerp(475.0f, hit.x, progress), std::lerp(375.0f, hit.y, progress) },
			{ 122.0f, 39.0f }, 1.0f, angle);
	}
	if (time_ >= kImpactTime && time_ < kImpactTime + kBurstSeconds) {
		const float progress = (time_ - kImpactTime) / kBurstSeconds;
		const float size = std::lerp(105.0f, 236.0f, progress);
		setPose(impact_, hit, { size, size }, 1.0f - progress);
	}
}

void InstructionsScene::DrawSprite() {
	TKM::SpriteCommon::GetInstance()->DrawSetCommon();
	panel_.Draw();
	animation_.Draw();
}

void InstructionAnimation::Draw() {
	player_.Draw();
	if (time_ < kImpactTime || time_ >= kRespawnTime) { virus_.Draw(); }
	if (time_ >= kShotTime && time_ < kImpactTime) { shot_.Draw(); }
	if (time_ >= kImpactTime && time_ < kImpactTime + kBurstSeconds) { impact_.Draw(); }
}
