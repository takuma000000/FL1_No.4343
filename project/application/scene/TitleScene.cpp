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
	constexpr float kTransformStart = 0.58f;
	constexpr float kRevealBody = 0.91f;
	constexpr float kTransformEnd = 1.27f;
	constexpr float kLeapStart = 1.63f;
	constexpr float kMouthApproachEnd = 2.46f;
	constexpr float kPassageEntryTime = 2.79f;
	constexpr float kThroatTurnTime = 3.44f;
	constexpr float kIntroEnd = 4.25f;
	constexpr float kThroatBendStart = 0.30f;
	constexpr float kThroatBendRadius = 0.18f;
	constexpr float kThroatArcLength = kThroatBendRadius * std::numbers::pi_v<float> * 0.5f;
	constexpr float kCharacterScale = 0.105f;
	// 手足込みで約8.6ユニット。口の内側に入る直前の全高を約0.11に収める。
	constexpr float kMouthEntryScale = 0.013f;
	constexpr float kCharacterCenterY = 1.25f;
	constexpr float kGlowEnd = 1.52f;
	constexpr float kMouthOpenStart = 1.37f;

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

	// 口腔モデルと同じ中心線。舌の上を前進し、咽頭の曲がり角から下へ向かう。
	float ThroatPitch(float distance) {
		return std::clamp((distance - kThroatBendStart) / kThroatBendRadius,
			0.0f, std::numbers::pi_v<float> * 0.5f);
	}

	Vector3 ThroatPosition(float distance) {
		const float pitch = ThroatPitch(distance);
		return kMouthEntry + Vector3{
			0.0f,
			-kThroatBendRadius * (1.0f - std::cos(pitch))
				- (std::max)(0.0f, distance - kThroatBendStart - kThroatArcLength),
			(std::min)(distance, kThroatBendStart) + kThroatBendRadius * std::sin(pitch)
		};
	}

	float EaseBetween(float time, float start, float end) {
		const float t = std::clamp((time - start) / (end - start), 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}
}

void TitleScene::Initialize() {
	assert(dxCommon_ && srvManager_);

	introTime_ = 0.0f;
	nextGame_ = std::make_unique<GameScene>(dxCommon_, srvManager_);
	gamePrepared_ = false;
	introStarted_ = false;
	transitionRequested_ = false;
	spriteSettings_.Initialize(dxCommon_, GetSceneName());
	TKM::CameraManager::GetInstance()->Initialize({}, kRoomCamera, kRoomFocus);
	InitializeObjects();

	transformGlow_ = std::make_unique<TKM::Sprite>();
	transformGlow_->SetEditorEnabled(false);
	transformGlow_->Initialize(TKM::SpriteCommon::GetInstance(), dxCommon_,
		"resources/texture/screens/clinicTransformGlow.png");
	transformGlow_->SetAutoAdjustTextureSize(false);
	transformGlow_->SetAnchorPoint({ 0.5f, 0.5f });
	transformGlow_->SetTextureSize({ 256.0f, 256.0f });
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
	mouthClosed_ = makeObject("titleClinic/mouthClosed.obj");
	mouthClosed_->SetTranslate(kMouthEntry);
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
	transformGlow_.reset();
	for (auto& limb : limbs_) { limb.reset(); }
	character_.reset();
	vial_.reset();
	mouthClosed_.reset();
	mouth_.reset();
	patient_.reset();
	room_.reset();
	TKM::TextureManager::GetInstance()->Finalize();
	// タイトル上で先読みしたBGMは引き継ぎ、プレビューなどの再生だけを止める。
	TKM::AudioManager::GetInstance()->StopAllSounds();
	TKM::ModelManager::GetInstance()->Finalize();
}

void TitleScene::Update() {
	if (!introStarted_ && sceneManager_ && !sceneManager_->IsTransitioning()
		&& TKM::Input::GetInstance()->TriggerKey(DIK_SPACE)) {
		introStarted_ = true;
		nextGame_->BeginPreload();
	}
	if (introStarted_ && !gamePrepared_) {
		gamePrepared_ = nextGame_->PreloadNextResource();
	}

	if (introStarted_ && !transitionRequested_) {
		const float dt = TKM::DeltaTimeManager::GetInstance()->GetDeltaTime();
		introTime_ = (std::min)(introTime_ + dt, kIntroEnd);
	}
	UpdateIntroPose();
	spriteSettings_.Update();

	if (introStarted_ && gamePrepared_ && !transitionRequested_ && introTime_ >= kIntroEnd
		&& !sceneManager_->IsTransitioning()) {
		transitionRequested_ = true;
		sceneManager_->ChangeScene(std::move(nextGame_), TKM::SceneTransition::Type::Iris);
	}
}

void TitleScene::UpdateIntroPose() {
	const float windup = EaseBetween(introTime_, kTransformStart, kRevealBody);
	const float reveal = EaseBetween(introTime_, kRevealBody, kTransformEnd);
	const float jump = EaseBetween(introTime_, kLeapStart, kMouthApproachEnd);
	const float entry = EaseBetween(introTime_, kMouthApproachEnd, kPassageEntryTime);
	const float oralTravel = EaseBetween(introTime_, kPassageEntryTime, kThroatTurnTime);
	const float descent = EaseBetween(introTime_, kThroatTurnTime, kIntroEnd);
	const float passageDistance = MyMath::Lerp(-0.45f, 0.10f, entry) + 0.31f * oralTravel + 0.56f * descent;
	const float divePitch = ThroatPitch(passageDistance);
	const float tuck = EaseBetween(introTime_, 1.98f, kMouthApproachEnd);
	const float approach = EaseBetween(introTime_, 0.0f, 0.72f);
	const float mouthOpen = EaseBetween(introTime_, kMouthOpenStart, 2.03f);
	const Vector3 bottleLift{ 0.0f, 0.28f * windup * (1.0f - reveal), 0.0f };
	const float settle = std::sin(reveal * std::numbers::pi_v<float>);
	constexpr Vector3 characterStart{ kVialBase.x, kVialBase.y + 0.34f, kVialBase.z };

	// 机の上で瓶が身を縮め、浮き上がりながらひねって変身する。
	vial_->SetTranslate(kVialBase + bottleLift);
	vial_->SetRotate({ -0.23f * windup, 0.45f * windup, -0.30f * windup });
	vial_->SetScale({ 1.0f + 0.16f * windup, 1.0f - 0.18f * windup, 1.0f + 0.16f * windup });
	constexpr Vector3 mouthApproach{ kMouthEntry.x, kMouthEntry.y, kMouthEntry.z - 0.45f };
	Vector3 characterCenter = MyMath::Vector3Lerp(characterStart, mouthApproach, jump) + bottleLift;
	characterCenter.y += 0.55f * std::sin(jump * std::numbers::pi_v<float>);
	if (introTime_ >= kMouthApproachEnd) {
		characterCenter = ThroatPosition(passageDistance);
	}
	const float size = MyMath::Lerp(kCharacterScale, kMouthEntryScale, tuck);
	const float stretch = 1.0f + 0.21f * settle;
	const float centerOffset = kCharacterCenterY * size * stretch * tuck;
	character_->SetTranslate(characterCenter - Vector3{
		0.0f, centerOffset * std::cos(divePitch), centerOffset * std::sin(divePitch)
	});
	character_->SetScale({ size / stretch, size * stretch, size / stretch });
	const float turn = EaseBetween(introTime_, 1.17f, kLeapStart);
	const float launchYaw = std::atan2(mouthApproach.x - characterStart.x, mouthApproach.z - characterStart.z);
	const float visibleYaw = MyMath::Lerp(std::numbers::pi_v<float> + 0.45f * (1.0f - reveal), launchYaw, turn);
	character_->SetRotate({ divePitch - 0.22f * std::sin(jump * std::numbers::pi_v<float>),
		MyMath::Lerp(visibleYaw, 0.0f, tuck), -0.30f * (1.0f - reveal) });
	// 閉じた口元を下あご側に引き、唇の奥の口腔モデルを見せる。
	mouthClosed_->SetTranslate(kMouthEntry + Vector3{ 0.0f, -0.115f * mouthOpen, 0.045f * mouthOpen });
	mouthClosed_->SetScale({ 1.0f, MyMath::Lerp(1.0f, 0.12f, mouthOpen), 1.0f });

	for (std::size_t i = 0; i < limbs_.size(); ++i) {
		const float extension = EaseBetween(introTime_, kRevealBody + (i < 2 ? 0.035f : 0.12f),
			kTransformEnd + (i < 2 ? 0.0f : 0.05f));
		limbs_[i]->SetTranslate(kLimbs[i].pivot * MyMath::Lerp(0.28f, 1.0f, extension));
		const float limbScale = (std::max)(extension, 0.01f);
		limbs_[i]->SetScale({ limbScale, limbScale, limbScale });
		const float sweep = std::sin(extension * std::numbers::pi_v<float>);
		const float jumpPose = std::sin(jump * std::numbers::pi_v<float>) * (1.0f - tuck);
		limbs_[i]->SetRotate({ (i < 2 ? -0.92f : 0.43f) * jumpPose,
			0.0f, (i % 2 == 0 ? 1.0f : -1.0f) * (0.88f * sweep + 0.28f * jumpPose) });
	}

	constexpr Vector3 closeCamera{ -1.62f, 2.61f, -2.04f };
	const Vector3 chaseCamera = characterCenter + Vector3{ -0.74f, 0.31f, -1.72f };
	Vector3 eye = MyMath::Vector3Lerp(kRoomCamera, closeCamera, approach);
	eye = MyMath::Vector3Lerp(eye, chaseCamera, EaseBetween(introTime_, 1.52f, 2.19f));
	const float closeIn = EaseBetween(introTime_, 2.17f, kPassageEntryTime);
	const float cameraDistance = passageDistance - 0.23f;
	eye = MyMath::Vector3Lerp(eye, ThroatPosition(cameraDistance), closeIn);
	Vector3 focus = MyMath::Vector3Lerp(kRoomFocus, characterStart, approach);
	focus = MyMath::Vector3Lerp(focus, characterCenter, jump);
	// 自機を追い続け、舌の奥のカーブに沿って視線を下へ回す。
	focus = MyMath::Vector3Lerp(focus, ThroatPosition(passageDistance + 0.025f), closeIn);
	const float throughMouth = EaseBetween(introTime_, kPassageEntryTime, kThroatTurnTime);
	const Vector3 direction = focus - eye;
	auto* manager = TKM::CameraManager::GetInstance();
	auto* mainCamera = manager->GetMainCamera();
	mainCamera->SetTranslate(eye);
	mainCamera->SetRotate({ -std::atan2(direction.y, std::hypot(direction.x, direction.z)),
		std::atan2(direction.x, direction.z), 0.0f });
	mainCamera->SetFovY(MyMath::Lerp(MyMath::Lerp(0.65f, 0.57f, approach), 0.79f, throughMouth));
	mainCamera->SetNearClip(MyMath::Lerp(0.1f, 0.012f, closeIn));
	auto* activeCamera = manager->Update();
	for (auto* object : { room_.get(), patient_.get(), mouth_.get(), mouthClosed_.get(), vial_.get(), character_.get() }) {
		object->SetCamera(activeCamera);
		object->Update();
	}
	for (auto& limb : limbs_) {
		limb->SetCamera(activeCamera);
		limb->Update();
	}
	// 変身の光を薬瓶の位置に重ね、モデル交代の瞬間に発光のピークを合わせる。
	showTransformGlow_ = introTime_ > 0.72f && introTime_ < kGlowEnd;
	if (showTransformGlow_) {
		const Vector3 glowPosition = characterStart + bottleLift;
		const Vector3 viewPosition = MyMath::Transform(glowPosition, activeCamera->GetViewMatrix());
		showTransformGlow_ = viewPosition.z > 0.08f;
		if (showTransformGlow_) {
			const Vector3 ndc = MyMath::Transform(glowPosition, activeCamera->GetViewProjectionMatrix());
			const float width = static_cast<float>(TKM::WindowsAPI::GetClientWidth());
			const float height = static_cast<float>(TKM::WindowsAPI::GetClientHeight());
			const float spread = EaseBetween(introTime_, 0.72f, kGlowEnd);
			const float glowSize = MyMath::Lerp(200.0f, height * 1.20f, spread);
			const float opacity = EaseBetween(introTime_, 0.72f, kRevealBody - 0.045f)
				* (1.0f - EaseBetween(introTime_, kRevealBody + 0.04f, kGlowEnd));
			transformGlow_->SetPosition({ (ndc.x * 0.5f + 0.5f) * width, (0.5f - ndc.y * 0.5f) * height });
			transformGlow_->SetSize({ glowSize, glowSize });
			transformGlow_->SetRotation(0.85f * spread);
			transformGlow_->SetColor({ 1.0f, 1.0f, 1.0f, opacity });
			transformGlow_->Update();
		}
	}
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
	if (introTime_ < 2.03f) { mouthClosed_->Draw(dxCommon_); }
	if (introTime_ < kRevealBody) {
		vial_->Draw(dxCommon_);
	} else {
		character_->Draw(dxCommon_);
		for (const auto& limb : limbs_) { limb->Draw(dxCommon_); }
	}
}

void TitleScene::DrawSprite() {
	if (!introStarted_) { spriteSettings_.DrawFront(); }
	if (showTransformGlow_) {
		TKM::SpriteCommon::GetInstance()->DrawSetCommon();
		transformGlow_->Draw();
	}
}

void TitleScene::DrawBack() {
	if (!introStarted_) { spriteSettings_.DrawBack(); }
}
