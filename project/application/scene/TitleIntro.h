#pragma once

#include "Object3d.h"
#include "Sprite.h"

#include <array>
#include <memory>

// 診察室のモデルと、薬瓶の変身から喉への飛び込みまでを管理する。
class TitleIntro {
public:
	void Initialize(TKM::DirectXCommon* dxCommon);
	void Finalize();
	void Update(float deltaTime);
	void Draw3D();
	void DrawEffects();
	bool IsFinished() const { return introTime_ >= kIntroEnd; }

private:
	static constexpr float kIntroEnd = 4.25f;

	void InitializeObjects();
	void UpdatePose();

	TKM::DirectXCommon* dxCommon_ = nullptr;
	std::unique_ptr<TKM::Object3d> room_;
	std::unique_ptr<TKM::Object3d> patient_;
	std::unique_ptr<TKM::Object3d> mouth_;
	std::unique_ptr<TKM::Object3d> mouthClosed_;
	std::unique_ptr<TKM::Object3d> vial_;
	std::unique_ptr<TKM::Object3d> character_;
	std::array<std::unique_ptr<TKM::Object3d>, 4> limbs_;
	std::unique_ptr<TKM::Sprite> transformGlow_;

	float introTime_ = 0.0f;
	bool showTransformGlow_ = false;
};
