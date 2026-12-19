#include "TitleScene.h"

#include "AudioManager.h"
#include "DeltaTimeManager.h"
#include "Input.h"
#include "ModelManager.h"
#include "Object3dCommon.h"
#include "SceneManager.h"
#include "SpriteCommon.h"
#include "TextureManager.h"
#include "WindowsAPI.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <numbers>

namespace {
	constexpr Vector3 kRoomCamera{ 0.15f, 3.65f, -7.7f };
	constexpr Vector3 kRoomFocus{ -0.20f, 2.45f, 1.80f };
	constexpr Vector3 kVialBase{ -1.02f, 1.975f, 0.10f };
	constexpr Vector3 kMouthEntry{ 2.0f, 3.18f, 1.13f };
	constexpr float kTransformStart = 0.54f;
	constexpr float kTransformEnd = 1.03f;
	constexpr float kLeapStart = 1.28f;
	constexpr float kLeapEnd = 2.32f;
	constexpr float kIntroEnd = 2.58f;

	struct Limb {
		const char* model;
		Vector3 pivot;
	};

	// ゲーム本編と同じパーツと支点を使い、薬瓶から変身した姿をつなげる。
	constexpr std::array<Limb, 4> kLimbs{{
		{ "player/walk_left_arm.obj",   { -1.83f,  1.76f, 0.02f } },
		{ "player/walk_right_arm.obj",  {  1.83f,  1.76f, 0.02f } },
		{ "player/walk_left_boot.obj",  { -0.94f, -2.57f, 0.49f } },
		{ "player/walk_right_boot.obj", {  0.94f, -2.57f, 0.49f } },
	}};

	float EaseBetween(float time, float start, float end) {
		const float t = std::clamp((time - start) / (end - start), 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}
}

void TitleScene::Initialize() {
	assert(dxCommon_ && srvManager_);

	introTime_ = 0.0f;
	introStarted_ = false;
	transitionRequested_ = false;
	spriteSettings_.Initialize(dxCommon_, GetSceneName());
	TKM::CameraManager::GetInstance()->Initialize({}, kRoomCamera, kRoomFocus);
	InitializeObjects();

	blackout_ = std::make_unique<TKM::Sprite>();
	blackout_->SetEditorEnabled(false);
	blackout_->Initialize(TKM::SpriteCommon::GetInstance(), dxCommon_, "resources/texture/others/white1x1.png");
	blackout_->SetAutoAdjustTextureSize(false);
	blackout_->SetAnchorPoint({ 0.0f, 0.0f });
	blackout_->SetTextureSize({ 1.0f, 1.0f });
	blackout_->SetSize({ static_cast<float>(TKM::WindowsAPI::GetClientWidth()),
		static_cast<float>(TKM::WindowsAPI::GetClientHeight()) });
	UpdateIntroPose();
}

void TitleScene::InitializeObjects() {
	const auto makeObject = [this](const char* model) {
		auto object = std::make_unique<TKM::Object3d>();
		object->Initialize(TKM::Object3dCommon::GetInstance(), dxCommon_);
		object->SetModel(model);
		// 診察室の陰影はモデル側に入れてある。
		object->SetUseObjectColor(true);
		object->SetObjectLightingEnabled(false);
		return object;
	};

	room_ = makeObject("titleClinic/room.obj");
	patient_ = makeObject("titleClinic/patient.obj");
	mouth_ = makeObject("titleClinic/mouth.obj");
	mouth_->SetTranslate(kMouthEntry);
	vial_ = makeObject("titleClinic/vial.obj");
	vial_->SetTranslate(kVialBase);
	character_ = makeObject("player/walk_body.obj");
	for (std::size_t i = 0; i < limbs_.size(); ++i) {
		limbs_[i] = makeObject(kLimbs[i].model);
		limbs_[i]->SetParent(character_.get());
	}
}

void TitleScene::Finalize() {
	spriteSettings_.Finalize();
	blackout_.reset();
	for (auto& limb : limbs_) { limb.reset(); }
	character_.reset();
	vial_.reset();
	mouth_.reset();
	patient_.reset();
	room_.reset();
	TKM::TextureManager::GetInstance()->Finalize();
	TKM::AudioManager::GetInstance()->Finalize();
	TKM::ModelManager::GetInstance()->Finalize();
}

void TitleScene::Update() {
	if (!introStarted_ && sceneManager_ && !sceneManager_->IsTransitioning()
		&& TKM::Input::GetInstance()->TriggerKey(DIK_SPACE)) {
		introStarted_ = true;
	}

	if (introStarted_ && !transitionRequested_) {
		const float dt = TKM::DeltaTimeManager::GetInstance()->GetDeltaTime();
		introTime_ = (std::min)(introTime_ + dt, kIntroEnd);
	}
	UpdateIntroPose();
	spriteSettings_.Update();

	if (introStarted_ && !transitionRequested_ && introTime_ >= kIntroEnd
		&& !sceneManager_->IsTransitioning()) {
		transitionRequested_ = true;
		sceneManager_->ChangeScene("GAME", TKM::SceneTransition::Type::DiagonalWipe);
	}
}

void TitleScene::UpdateIntroPose() {
	const float change = EaseBetween(introTime_, kTransformStart, kTransformEnd);
	const float leap = EaseBetween(introTime_, kLeapStart, kLeapEnd);
	const float approach = EaseBetween(introTime_, 0.0f, 0.82f);
	const float mouthOpen = EaseBetween(introTime_, 1.12f, 1.68f);
	const float enterMouth = EaseBetween(introTime_, 2.06f, 2.39f);
	constexpr Vector3 characterStart{ kVialBase.x, kVialBase.y + 0.37f, kVialBase.z };

	Vector3 characterPosition = MyMath::Vector3Lerp(characterStart, kMouthEntry, leap);
	characterPosition.y += 1.02f * std::sin(leap * std::numbers::pi_v<float>);
	character_->SetTranslate(characterPosition);
	const float size = 0.105f * (1.0f - 0.87f * enterMouth);
	character_->SetScale({ size, size, size });
	const float turn = EaseBetween(introTime_, 1.04f, 1.48f);
	const float launchYaw = std::atan2(kMouthEntry.x - characterStart.x, kMouthEntry.z - characterStart.z);
	character_->SetRotate({ -0.20f * std::sin(leap * std::numbers::pi_v<float>),
		MyMath::Lerp(std::numbers::pi_v<float>, launchYaw, turn), 0.0f });
	vial_->SetScale({ 1.0f + 0.08f * change, 1.0f - 0.10f * change, 1.0f + 0.08f * change });
	mouth_->SetScale({ 1.0f, MyMath::Lerp(0.17f, 1.18f, mouthOpen), 1.0f });

	for (std::size_t i = 0; i < limbs_.size(); ++i) {
		limbs_[i]->SetTranslate(kLimbs[i].pivot * MyMath::Lerp(0.35f, 1.0f, change));
		const float limbScale = (std::max)(change, 0.01f);
		limbs_[i]->SetScale({ limbScale, limbScale, limbScale });
		limbs_[i]->SetRotate({ (i < 2 ? -0.66f : 0.38f) * std::sin(leap * std::numbers::pi_v<float>),
			0.0f, (i % 2 == 0 ? 0.26f : -0.26f) * std::sin(leap * std::numbers::pi_v<float>) });
	}

	constexpr Vector3 closeCamera{ -1.84f, 2.70f, -2.68f };
	const Vector3 chaseCamera = characterPosition + Vector3{ -1.02f, 0.37f, -2.12f };
	Vector3 eye = MyMath::Vector3Lerp(kRoomCamera, closeCamera, approach);
	eye = MyMath::Vector3Lerp(eye, chaseCamera, EaseBetween(introTime_, 1.23f, 1.79f));
	eye = MyMath::Vector3Lerp(eye, kMouthEntry + Vector3{ 0.0f, 0.014f, -0.29f }, enterMouth);
	Vector3 focus = MyMath::Vector3Lerp(kRoomFocus, characterStart, approach);
	focus = MyMath::Vector3Lerp(focus, characterPosition, leap);
	focus = MyMath::Vector3Lerp(focus, kMouthEntry + Vector3{ 0.0f, 0.0f, 0.05f }, enterMouth);
	const Vector3 direction = focus - eye;
	auto* manager = TKM::CameraManager::GetInstance();
	auto* mainCamera = manager->GetMainCamera();
	mainCamera->SetTranslate(eye);
	mainCamera->SetRotate({ -std::atan2(direction.y, std::hypot(direction.x, direction.z)),
		std::atan2(direction.x, direction.z), 0.0f });
	mainCamera->SetFovY(MyMath::Lerp(0.65f, 0.57f, approach));
	auto* activeCamera = manager->Update();
	for (auto* object : { room_.get(), patient_.get(), mouth_.get(), vial_.get(), character_.get() }) {
		object->SetCamera(activeCamera);
		object->Update();
	}
	for (auto& limb : limbs_) {
		limb->SetCamera(activeCamera);
		limb->Update();
	}
	blackout_->SetColor({ 0.0f, 0.0f, 0.0f, EaseBetween(introTime_, 2.23f, 2.46f) });
	blackout_->Update();
}

void TitleScene::Draw() {
	DrawBack();
	Draw3D();
	DrawSprite();
}

void TitleScene::Draw3D() {
	TKM::Object3dCommon::GetInstance()->DrawSetCommon();
	room_->Draw(dxCommon_);
	patient_->Draw(dxCommon_);
	mouth_->Draw(dxCommon_);
	if (introTime_ < 0.78f) {
		vial_->Draw(dxCommon_);
	} else if (introTime_ < kLeapEnd) {
		character_->Draw(dxCommon_);
		for (const auto& limb : limbs_) { limb->Draw(dxCommon_); }
	}
}

void TitleScene::DrawSprite() {
	if (!introStarted_) { spriteSettings_.DrawFront(); }
	if (introTime_ > 2.23f) {
		TKM::SpriteCommon::GetInstance()->DrawSetCommon();
		blackout_->Draw();
	}
}

void TitleScene::DrawBack() {
	if (!introStarted_) { spriteSettings_.DrawBack(); }
}
