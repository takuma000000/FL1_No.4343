#define NOMINMAX
#include "GameScene.h"
#include "CameraManager.h"
#include "ParticleManager.h"
#include "DeltaTimeManager.h"
#include "Logger.h"

using namespace TKM;

void GameScene::Initialize() {
	/// ──────────────── NULLチェック ────────────────
	assert(this != nullptr && "this is nullptr in GameScene::Initialize");
	assert(dxCommon_ != nullptr && "dxCommon is nullptr in GameScene::Initialize");

	/// ──────────────── 各種初期化処理 ───────────────
	InitializeCamera();
	InitializeObjects();
	collisionSettings_.Initialize(sphere_.get(), player_.get());
	objectSettings_.Initialize(sphere_.get(), player_.get());
	InitializeSprite();
	spriteSettings_.Initialize();

	/// ──────────────── パーティクル初期化 ───────────────
	auto particleManager = TKM::ParticleManager::GetInstance();
	particleManager->Initialize(dxCommon_, srvManager_, TKM::CameraManager::GetInstance()->GetMainCamera());

	/// ──────────────── ライトの初期化 ───────────────
	directionalLight_ = std::make_unique<DirectionalLight>();
	directionalLight_->Initialize({ 1.0f, 0.0f, 0.0f, 1.0f }, { 1.0f, 0.0f, 0.0f }, 1.0f);
}

void GameScene::Finalize() {
	/// ──────── 敵の終了処理 ────────
	if (enemyManager_) {
		enemyManager_->Clear();
		enemyManager_.reset();
	}

	/// ──────────────── スプライト設定終了 ───────────────
	spriteSettings_.Finalize();

	/// ──────────────── 当たり判定設定終了 ───────────────
	collisionSettings_.Finalize();

	/// ──────────────── オブジェクト設定終了 ───────────────
	objectSettings_.Finalize();

	/// ──────────────── 各種終了処理 ───────────────
	TextureManager::GetInstance()->Finalize();
	AudioManager::GetInstance()->Finalize();
	ModelManager::GetInstance()->Finalize();

	/// ──────────────── パーティクルの終了 ───────────────
	ParticleManager::GetInstance()->ClearAllGroups();
}

void GameScene::Update() {
	const float deltaTime = TKM::DeltaTimeManager::GetInstance()->GetDeltaTime();

#ifdef USE_IMGUI
	// 描画用行列を作る前に、追従設定とデバッグカメラ切り替えを反映する
	ImGuiDebug();
#endif

	/// ──────────────── カメラ更新 ───────────────
	UpdateActiveCamera();

	/// ──────────────── 3Dオブジェクト更新 ───────────────
	// Player内で移動→追従カメラ行列→オブジェクト行列の順に更新する
	if (player_) {
		player_->Update();
	}

	// テスト用Sphere更新
	if (sphere_) {
		sphere_->Update();
	}

	/// ──────────────── スプライト更新 ───────────────
	logoSprite_->Update();      // TKMAXロゴ更新
	uvCheckerSprite_->Update(); // UVチェッカー更新

	/// ──────── 敵更新 ────────
	if (enemyManager_ && player_) {
		enemyManager_->Update(deltaTime, player_->GetPos());
	}

	/// ──────────────── ライト更新 ───────────────
	if (directionalLight_) {
		directionalLight_->Update();
	}

	/// ──────────────── パーティクル更新 ───────────────
	TKM::ParticleManager::GetInstance()->Update();

}

void GameScene::Draw() {
	DrawBack();
	Draw3D();
	DrawSprite();
}

void GameScene::Draw3D() {
	/// ──────────────── 3Dオブジェクト描画 ───────────────
	Object3dCommon::GetInstance()->DrawSetCommon();

	// テスト用Sphere描画
	if (sphere_) {
		sphere_->Draw(dxCommon_);
	}

	if (player_) {
		player_->Draw(dxCommon_);
	}

	/// ──────── 敵描画 ────────
	if (enemyManager_) {
		enemyManager_->Draw();

#ifdef USE_IMGUI
		// JSONのcollisionRadiusを球形のデバッグラインで表示する。
		enemyManager_->AddCollisionDebugLines();
#endif
	}

	/// ──────────────── パーティクル描画 ───────────────
	ParticleManager::GetInstance()->Draw();
}

void GameScene::DrawSprite() {
	/// ──────────────── 2D描画共通設定 ───────────────
	TKM::SpriteCommon::GetInstance()->DrawSetCommon();

	/// ──────────────── 前面スプライト描画 ───────────────
	uvCheckerSprite_->Draw(); // UVチェッカー描画
}

void GameScene::DrawBack() {
	/// ──────────────── 背景描画共通設定 ───────────────
	TKM::SpriteCommon::GetInstance()->DrawSetCommon();

	/// ──────────────── TKMAXロゴ背景描画 ───────────────
	logoSprite_->Draw();
}

TKM::Camera* GameScene::UpdateActiveCamera() {
	auto activeCamera = TKM::CameraManager::GetInstance()->Update();

	if (activeCamera) {
		TKM::ParticleManager::GetInstance()->SetCamera(activeCamera);

		sphere_->SetCamera(activeCamera); // テスト用Sphereにカメラを設定
		player_->SetCamera(activeCamera); // プレイヤーにカメラを設定
		if (enemyManager_) {
			enemyManager_->SetCamera(activeCamera);
		}
	}

	return activeCamera;
}

// *-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*
// スプライトを作成し、初期化する
// *-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*
void GameScene::InitializeSprite() {
	/// TKMAXロゴを生成する
	logoSprite_ = std::make_unique<TKM::Sprite>();
	logoSprite_->Initialize(
		TKM::SpriteCommon::GetInstance(),
		dxCommon_,
		"./resources/texture/TKMAX_logo.png"
	);

	// 画像の中心を画面中央へ配置する
	logoSprite_->SetAnchorPoint({ 0.5f, 0.5f });
	logoSprite_->SetPosition({
		static_cast<float>(TKM::WindowsAPI::GetClientWidth()) * 0.5f,
		static_cast<float>(TKM::WindowsAPI::GetClientHeight()) * 0.5f
		});

	// 元画像と同じサイズで表示する
	logoSprite_->SetAutoAdjustTextureSize(false);
	logoSprite_->SetTextureSize({ 459.0f, 287.0f });
	logoSprite_->SetSize({ 459.0f, 287.0f });
	logoSprite_->Update();

	/// UVチェッカーを生成する
	uvCheckerSprite_ = std::make_unique<TKM::Sprite>();
	uvCheckerSprite_->Initialize(
		TKM::SpriteCommon::GetInstance(),
		dxCommon_,
		"./resources/texture/uvChecker.png"
	);

	// 画像の中心を画面中央へ配置する
	uvCheckerSprite_->SetAnchorPoint({ 0.5f, 0.5f });
	uvCheckerSprite_->SetPosition({
		static_cast<float>(TKM::WindowsAPI::GetClientWidth()) * 0.5f,
		static_cast<float>(TKM::WindowsAPI::GetClientHeight()) * 0.5f
		});

	// 元画像と同じサイズで表示する
	uvCheckerSprite_->SetAutoAdjustTextureSize(false);
	uvCheckerSprite_->SetTextureSize({ 512.0f, 512.0f });
	uvCheckerSprite_->SetSize({ 512.0f, 512.0f });
	uvCheckerSprite_->Update();
}

// *-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*
// 3Dオブジェクトを作成し、初期化する
// *-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*
void GameScene::InitializeObjects() {
	auto* mainCamera = TKM::CameraManager::GetInstance()->GetMainCamera();

	// テスト用Sphere生成
	sphere_ = std::make_unique<TKM::Object3d>();
	sphere_->Initialize(
		TKM::Object3dCommon::GetInstance(),
		dxCommon_
	);
	// モデル設定
	sphere_->SetModel("plane.obj");
	// 座標・スケール設定
	constexpr Vector3 kSpherePosition = { 0.0f, 5.0f, 0.0f };
	constexpr Vector3 kSphereScale = { 3.0f, 3.0f, 3.0f };
	sphere_->SetTranslate(kSpherePosition);
	sphere_->SetScale(kSphereScale);
	sphere_->SetCamera(mainCamera);

	// プレイヤー生成・初期化
	player_ = std::make_unique<Player>();
	player_->Initialize(dxCommon_);
	player_->SetCamera(mainCamera);
	if (mainCamera) {
		player_->SetFollowCamera(mainCamera, mainCamera->GetTranslate());
	}

	// 敵管理を生成し、敵データを読み込む
	enemyManager_ = std::make_unique<EnemyManager>();
	std::string errorMessage;
	if (!enemyManager_->Initialize(
		dxCommon_,
		mainCamera,
		"resources/data/enemy",
		errorMessage
	)) {
		Logger::Log("[Enemy] Failed to initialize enemy manager.\n" + errorMessage + "\n");
		return;
	}

	constexpr Vector3 kBasicVirusPosition = { -15.0f, 0.0f, 0.0f };
	if (!enemyManager_->Spawn("BasicVirus", kBasicVirusPosition, errorMessage)) {
		Logger::Log("[Enemy] Failed to spawn BasicVirus.\n" + errorMessage + "\n");
		return;
	}
}

// *-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*
// カメラを作成し、設定を読み込む
// *-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*
void GameScene::InitializeCamera() {
	/// ──────────────── カメラ初期値 ───────────────
	Vector3 mainRot = { 0.0f, 0.0f, 0.0f };
	Vector3 mainPos = { 0.0f, 0.0f, -60.0f };
	Vector3 debugTarget = { 0.0f, 0.0f, 0.0f };

	/// ──────────────── カメラマネージャー初期化 ───────────────
	TKM::CameraManager::GetInstance()->Initialize(mainRot, mainPos, debugTarget);

	// 通常カメラの設定を読み込む（追従設定はFollowCameraが別JSONから読み込む）
	auto mainCamera = TKM::CameraManager::GetInstance()->GetMainCamera();
	if (mainCamera) {
		mainCamera->SetSettingsPath("resources/data/mainCamera.json");
		mainCamera->LoadSettings();
		mainCamera->Update();
	}

}

void GameScene::ImGuiDebug() {
#ifdef USE_IMGUI
	// ──────────────── カメラ表示 ───────────────
	// デバッグカメラの切り替え表示
	TKM::CameraManager::GetInstance()->ImGuiDebug();
	// 追従中は最終座標ではなく、専用の追従パラメータを編集する
	if (player_) {
		player_->ImGuiFollowCamera();
	}
	// ──────────────── オブジェクト編集 ───────────────
	objectSettings_.ImGuiDebug();

	// ──────────────── スプライト編集 ───────────────
	spriteSettings_.ImGuiDebug();

	// ──────────────── 敵管理 ───────────────
	if (enemyManager_) {
		enemyManager_->ImGuiDebug();
	}
#endif
}

