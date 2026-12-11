#include "PostEffectEditorScene.h"

#if defined(_DEBUG) && defined(USE_IMGUI)
#include "CameraManager.h"
#include "DeltaTimeManager.h"
#include "Object3dCommon.h"
#include <cmath>

void PostEffectEditorScene::Initialize() {
	auto* cameras = TKM::CameraManager::GetInstance();
	cameras->Initialize({ 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, -12.0f }, { 0.0f, 1.0f, 0.0f });
	cameras->SetUseDebugCamera(false);
	auto* camera = cameras->Update();

	// 霧や輪郭線の差が見えるよう、同じモデルを異なる奥行きに置く。
	constexpr Vector3 positions[] = {
		{ -3.0f, 1.0f, 0.0f }, { 0.0f, 1.0f, 6.0f }, { 4.0f, 1.0f, 14.0f }
	};
	constexpr Vector4 colors[] = {
		{ 0.2f, 0.65f, 1.0f, 1.0f }, { 1.0f, 0.55f, 0.25f, 1.0f }, { 0.4f, 0.9f, 0.5f, 1.0f }
	};
	for (size_t i = 0; i < models_.size(); ++i) {
		auto& model = models_[i];
		model.Initialize(TKM::Object3dCommon::GetInstance(), dxCommon_);
		model.SetModel("sphere.obj");
		model.SetTranslate(positions[i]);
		model.SetColor(colors[i]);
		model.SetUseObjectColor(true);
		model.SetCamera(camera);
		model.Update();
	}
	editor_.Initialize(dxCommon_);
	editor_.Select(TKM::PostEffectPreview::None);
}

void PostEffectEditorScene::Finalize() {
	editor_.Finalize();
}

void PostEffectEditorScene::Update() {
	const float deltaTime = TKM::DeltaTimeManager::GetInstance()->GetDeltaTime();
	if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
		time_ = static_cast<float>(std::fmod(static_cast<double>(time_) + deltaTime, 6.283185307));
	}
	// 中央のモデルを往復させ、モーションブラーを比較できるようにする。
	models_[1].SetTranslate({ std::sin(time_ * 2.0f) * 2.0f, 1.0f, 6.0f });
	for (auto& model : models_) {
		model.Update();
	}
	editor_.Update(deltaTime, true);
}

void PostEffectEditorScene::Draw3D() {
	TKM::Object3dCommon::GetInstance()->DrawSetCommon();
	for (auto& model : models_) {
		model.Draw(dxCommon_);
	}
}
#endif
