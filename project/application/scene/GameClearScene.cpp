#include "GameClearScene.h"
#include "SceneManager.h"
#include "Input.h"
#include "DeltaTimeManager.h"
#include "SpriteCommon.h"


#include "AudioManager.h"
#include "TextureManager.h"
#include "ModelManager.h"
#include "Object3dCommon.h"

#include <algorithm>
#include <cassert>
#include <string>

#ifdef USE_IMGUI
#include "imgui.h"
#endif

void GameClearScene::Initialize() {
	/// ──────────────── NULLチェック ────────────────
	assert(dxCommon_ != nullptr && "dxCommon is nullptr in GameClearScene::Initialize");
	assert(srvManager_ != nullptr && "srvManager is nullptr in GameClearScene::Initialize");

	/// ──────────────── 各種初期化処理 ───────────────

	InitializeObjects();
	InitializeSprite();
	InitializeScore();
	InitializeCamera();

	// 浄化後の組織を背景に置き、クリア表示の後ろで穏やかに血流を動かす。
	skybox_.Initialize(dxCommon_, srvManager_, "resources/skybox/healthyBloodstream.dds", true);
	skybox_.SetDefaultFlowSpeed(7.0f);
	skybox_.InitializeSettings("resources/data/clearSkybox.json");
	skybox_.SetCamera(TKM::CameraManager::GetInstance()->GetMainCamera());

	/// ──────────────── ライトの初期化 ───────────────
	directionalLight_ = std::make_unique<TKM::DirectionalLight>();
	directionalLight_->Initialize(
		{ 1.0f, 1.0f, 1.0f, 1.0f },
		{ 0.0f, -1.0f, 0.0f },
		1.0f
	);
}

void GameClearScene::Finalize() {
	spriteSettings_.Finalize();

	/// ──────────────── ライトの終了 ───────────────
	directionalLight_.reset();

	/// ──────────────── 各種終了処理 ───────────────
	TKM::TextureManager::GetInstance()->Finalize();
	TKM::AudioManager::GetInstance()->Finalize();
	TKM::ModelManager::GetInstance()->Finalize();
}

void GameClearScene::Update() {
	// 押した瞬間だけ遷移し、キーを押しっぱなしにしても次の画面に持ち越さない。
	if (sceneManager_ && TKM::Input::GetInstance()->TriggerKey(DIK_SPACE)) {
		sceneManager_->ChangeScene("TITLE", TKM::SceneTransition::Type::DiagonalWipe);
	}

	spriteSettings_.Update();

	/// ──────────────── カメラ更新 ───────────────
	UpdateActiveCamera();
	const float deltaTime = TKM::DeltaTimeManager::GetInstance()->GetDeltaTime();
	skybox_.UpdateRotation(deltaTime);
	if (!sceneManager_ || !sceneManager_->IsTransitioning()) {
		UpdateScore(deltaTime);
	}

	/// ──────────────── ライト更新 ───────────────
	directionalLight_->Update();

#ifdef USE_IMGUI
	/// ──────────────── デバッグ表示更新 ───────────────
	ImGuiDebug();
#endif
}

void GameClearScene::Draw() {
	DrawBack();
	Draw3D();
	DrawSprite();
}

void GameClearScene::Draw3D() {
	/// ──────────────── 3Dオブジェクト描画 ───────────────
	TKM::Object3dCommon::GetInstance()->DrawSetCommon();
}

void GameClearScene::DrawSprite() {
	spriteSettings_.DrawFront();
	defeatedVirus_.Draw();
	multiplicationSign_.Draw();
	for (std::size_t i = 0; i < visibleDigits_; ++i) {
		scoreDigits_[i]->Draw();
	}
}

namespace {
	constexpr char kScoreGlyphs[] = "resources/texture/screens/clearScoreGlyphs.png";
	constexpr float kGlyphWidth = 88.0f;
	constexpr float kGlyphHeight = 112.0f;
}

void GameClearScene::InitializeScore() {
	const auto setup = [this](TKM::Sprite& sprite, const char* texture, const Vector2& sourceSize) {
		sprite.SetEditorEnabled(false);
		sprite.Initialize(TKM::SpriteCommon::GetInstance(), dxCommon_, texture);
		sprite.SetAnchorPoint({ 0.5f, 0.5f });
		sprite.SetAutoAdjustTextureSize(false);
		sprite.SetTextureSize(sourceSize);
	};
	setup(defeatedVirus_, "resources/texture/screens/defeatedVirus.png", { 192.0f, 192.0f });
	setup(multiplicationSign_, kScoreGlyphs, { kGlyphWidth, kGlyphHeight });
	multiplicationSign_.SetTextureLeftTop({ 10.0f * kGlyphWidth, 0.0f });

	// 確定値に必要な桁ぶんを用意し、演出中は描画バッファを増やさない。
	const auto digitCount = std::to_string(defeatedCount_).size();
	for (std::size_t i = 0; i < digitCount; ++i) {
		auto sprite = std::make_unique<TKM::Sprite>();
		setup(*sprite, kScoreGlyphs, { kGlyphWidth, kGlyphHeight });
		scoreDigits_.push_back(std::move(sprite));
	}
	LayoutScore();
}

void GameClearScene::UpdateScore(float deltaTime) {
	if (displayedCount_ == defeatedCount_ || !(deltaTime > 0.0f)) {
		return;
	}

	constexpr float kDelay = 0.20f;
	constexpr float kCountDuration = 1.0f;
	scoreTime_ += deltaTime;
	const float progress = std::clamp((scoreTime_ - kDelay) / kCountDuration, 0.0f, 1.0f);
	const auto count = progress >= 1.0f ? defeatedCount_
		: static_cast<std::size_t>(static_cast<double>(defeatedCount_) * progress);
	if (count != displayedCount_) {
		displayedCount_ = count;
		LayoutScore();
	}
}

void GameClearScene::LayoutScore() {
	const std::string digits = std::to_string(displayedCount_);
	visibleDigits_ = digits.size();

	// 1280×720のクリアカード中央に、アイコン・掛け算記号・数字を並べる。
	constexpr float kCenterX = 640.0f;
	constexpr float kCenterY = 374.0f;
	const float digitWidth = (std::min)(46.0f, 240.0f / static_cast<float>(visibleDigits_));
	const float rowWidth = 154.0f + digitWidth * static_cast<float>(visibleDigits_);
	const float left = kCenterX - rowWidth * 0.5f;
	defeatedVirus_.SetSize({ 110.0f, 110.0f });
	defeatedVirus_.SetPosition({ left + 55.0f, kCenterY });
	defeatedVirus_.Update();
	multiplicationSign_.SetSize({ 48.0f, 68.0f });
	multiplicationSign_.SetPosition({ left + 125.0f, kCenterY });
	multiplicationSign_.Update();
	for (std::size_t i = 0; i < visibleDigits_; ++i) {
		auto& digit = *scoreDigits_[i];
		digit.SetSize({ digitWidth, digitWidth * kGlyphHeight / kGlyphWidth });
		digit.SetPosition({ left + 154.0f + digitWidth * (static_cast<float>(i) + 0.5f), kCenterY });
		digit.SetTextureLeftTop({ kGlyphWidth * static_cast<float>(digits[i] - '0'), 0.0f });
		digit.Update();
	}
}

void GameClearScene::DrawBack() {
	skybox_.Draw();
	spriteSettings_.DrawBack();
}

TKM::Camera* GameClearScene::UpdateActiveCamera() {
	auto* camera = TKM::CameraManager::GetInstance()->Update();
	skybox_.SetCamera(camera);
	return camera;
}

// *-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*
// スプライトを作成し、初期化する
// *-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*
void GameClearScene::InitializeSprite() {
	spriteSettings_.Initialize(dxCommon_, GetSceneName());
}

// *-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*
// 3Dオブジェクトを作成し、初期化する
// *-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*
void GameClearScene::InitializeObjects() {}

// *-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*
// カメラを初期化する
// *-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*
void GameClearScene::InitializeCamera() {
	/// ──────────────── カメラ初期値 ───────────────
	const Vector3 mainRot = { 0.0f, 0.0f, 0.0f };
	const Vector3 mainPos = { 0.0f, 3.0f, -30.0f };
	const Vector3 debugTarget = { 0.0f, 0.0f, 0.0f };

	/// ──────────────── カメラマネージャー初期化 ───────────────
	auto* cameraManager = TKM::CameraManager::GetInstance();
	cameraManager->Initialize(mainRot, mainPos, debugTarget);

	/// ──────────────── 行列の即時更新 ───────────────
	if (auto* camera = cameraManager->GetMainCamera()) {
		camera->Update();
	}
}

void GameClearScene::ImGuiDebug() {
#ifdef USE_IMGUI
	skybox_.ImGuiUpdate();
#endif
}
