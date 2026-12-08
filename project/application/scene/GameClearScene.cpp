#include "GameClearScene.h"
#include "SceneManager.h"
#include "Input.h"
#include "DeltaTimeManager.h"


#include "AudioManager.h"
#include "TextureManager.h"
#include "ModelManager.h"
#include "Object3dCommon.h"

#include <cassert>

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
	InitializeCamera();

	// 浄化後の組織を背景に置き、クリア表示の後ろで穏やかに血流を動かす。
	skybox_.Initialize(dxCommon_, srvManager_, "resources/skybox/healthyBloodstream.dds", true);
	skybox_.SetDefaultFlowSpeed(7.0f);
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
	skybox_.UpdateRotation(TKM::DeltaTimeManager::GetInstance()->GetDeltaTime());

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
