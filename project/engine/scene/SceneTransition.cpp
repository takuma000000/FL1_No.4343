#define NOMINMAX

#include "SceneTransition.h"

#include "DeltaTimeManager.h"
#include "DirectXCommon.h"
#include "SpriteCommon.h"
#include "TextureManager.h"
#include "WindowsAPI.h"

#include <algorithm>
#include <cassert>
#include <cmath>

namespace {
	constexpr float kIrisClosedHold = 0.08f;
	constexpr const char* kFadeTexturePath =
		"./resources/texture/others/uvChecker.png";
}

namespace TKM {
	void SceneTransition::Initialize(DirectXCommon* dxCommon) {
		assert(dxCommon != nullptr
			&& "dxCommon is nullptr in SceneTransition::Initialize");

		TextureManager::GetInstance()->LoadTexture(kFadeTexturePath);

		fadeSprite_ = std::make_unique<Sprite>();
		fadeSprite_->SetEditorEnabled(false);
		fadeSprite_->Initialize(
			SpriteCommon::GetInstance(),
			dxCommon,
			kFadeTexturePath
		);
		fadeSprite_->SetPosition({ 0.0f, 0.0f });
		fadeSprite_->SetAnchorPoint({ 0.0f, 0.0f });
		fadeSprite_->SetAutoAdjustTextureSize(false);
		const auto& texture = TextureManager::GetInstance()->GetMetadata(kFadeTexturePath);
		fadeSprite_->SetTextureSize({
			static_cast<float>(texture.width),
			static_cast<float>(texture.height)
		});

		const float width = static_cast<float>(WindowsAPI::GetClientWidth());
		const float height = static_cast<float>(WindowsAPI::GetClientHeight());
		fadeSprite_->SetSize({ width, height });
		aspect_ = width / height;

		state_ = State::Idle;
		coverage_ = 0.0f;
		ApplyAppearance();
	}

	void SceneTransition::Update() {
		if (!fadeSprite_ || state_ == State::Idle) {
			return;
		}

		const float deltaTime =
			DeltaTimeManager::GetInstance()->GetDeltaTime();
		const float coverageStep = deltaTime / duration_;

		switch (state_) {
		case State::FadeOut:
			coverage_ = std::min(1.0f, coverage_ + coverageStep);
			if (coverage_ >= 1.0f) {
				state_ = State::Covered;
			}
			break;

		case State::FadeIn:
			// 浄化では泡が浮いて弾ける時間を取る。
			coverage_ = std::max(0.0f, coverage_ - (activeType_ == Type::Purification ? coverageStep * 0.5f : coverageStep));
			if (coverage_ <= 0.0f) {
				state_ = State::Idle;
			}
			break;

		case State::Covered:
			coveredTime_ += deltaTime;
			break;
		case State::Idle:
			break;
		}

		ApplyAppearance();
	}

	void SceneTransition::Draw() {
		if (!fadeSprite_ || coverage_ <= 0.0f) {
			return;
		}

		SpriteCommon::GetInstance()->DrawSetCommon();
		fadeSprite_->Draw();
	}

	void SceneTransition::StartFadeOut() {
		if (!fadeSprite_ || state_ != State::Idle) {
			return;
		}

		coverage_ = 0.0f;
		coveredTime_ = 0.0f;
		activeType_ = selectedType_;
		state_ = State::FadeOut;
		ApplyAppearance();
	}

	void SceneTransition::StartFadeIn() {
		if (!fadeSprite_) {
			return;
		}

		// シーン終了処理でテクスチャ管理が解放されても遷移側で再確保する
		TextureManager::GetInstance()->LoadTexture(kFadeTexturePath);

		coverage_ = 1.0f;
		state_ = State::FadeIn;
		ApplyAppearance();
	}

	bool SceneTransition::IsCovered() const {
		// 丸い遷移は閉じ切った黒画面を見せてから次のシーンへ進む。
		return state_ == State::Covered
			&& (activeType_ != Type::Iris || coveredTime_ >= kIrisClosedHold);
	}

	bool SceneTransition::IsActive() const {
		return state_ != State::Idle;
	}

	void SceneTransition::SetDuration(float duration) {
		duration_ = std::max(0.01f, duration);
	}

	void SceneTransition::ApplyAppearance() {
		if (!fadeSprite_) {
			return;
		}

		auto mask = Sprite::CoverageMask::Solid;
		Vector4 color = { 0.0f, 0.0f, 0.0f, coverage_ };
		switch (activeType_) {
		case Type::Fade:
			break;
		case Type::WhiteFlash:
			color = { 1.0f, 1.0f, 1.0f, state_ == State::FadeIn ? coverage_ * coverage_ : std::sqrt(coverage_) };
			break;
		case Type::DiagonalWipe:
			mask = Sprite::CoverageMask::Diagonal;
			color.w = 1.0f;
			break;
		case Type::Iris:
			mask = Sprite::CoverageMask::Iris;
			color.w = 1.0f;
			break;
		case Type::TileWipe:
			mask = Sprite::CoverageMask::Tiles;
			color.w = 1.0f;
			break;
		case Type::Purification:
			mask = state_ == State::FadeIn ? Sprite::CoverageMask::Purification : Sprite::CoverageMask::Infection;
			color = { 0.18f, 0.03f, 0.28f, 1.0f };
			break;
		case Type::Infection:
			mask = Sprite::CoverageMask::Infection;
			color = { 0.18f, 0.03f, 0.28f, 1.0f };
			break;
		case Type::CellMembrane:
			mask = Sprite::CoverageMask::CellMembrane;
			color = { 0.03f, 0.18f, 0.16f, 1.0f };
			break;
		}
		fadeSprite_->SetCoverageMask(mask, coverage_, aspect_);
		fadeSprite_->SetColor(color);
		fadeSprite_->Update();
	}
}
