#define NOMINMAX
#include "GameScene.h"
#include "GameClearScene.h"
#include "SceneManager.h"
#include "CameraManager.h"
#include "ParticleManager.h"
#include "ParticleEffects.h"
#include "DirectXCommon.h"
#include "DeltaTimeManager.h"
#include "Input.h"
#include "Logger.h"
#include "CollisionManager.h"
#include "Enemy.h"
#include "AudioManager.h"
#include "Model.h"
#include "ModelManager.h"
#include "TextureManager.h"
#include "../actor/enemy/data/EnemyDataLoader.h"

#include <algorithm>
#include <cmath>
#include <chrono>
#include <unordered_set>

using namespace TKM;

namespace {
	constexpr char kEnemyHitEffect[] = "enemy_hit";
	constexpr char kEnemyDefeatEffect[] = "enemy_defeat";
	constexpr char kEnemyDefeatRingEffect[] = "enemy_defeat_ring";
	constexpr const char* kDestinationEffects[] = { "destinationSmoke", "destinationEmbers" };
	constexpr char kGameBgm[] = "playBGM.wav";
	constexpr char kGameSkybox[] = "resources/skybox/bloodstream.dds";
	constexpr char kArrivalImpactEffect[] = "player_arrival";
	constexpr char kArrivalTrailEffect[] = "player_arrival_trail";
	constexpr float kTouchdownTime = 1.62f;
	constexpr float kArrivalDuration = 3.50f;
	constexpr float kFallHeight = 53.0f;
	constexpr float kTrailInterval = 0.055f;

	float SmoothProgress(float time, float start, float end) {
		const float t = std::clamp((time - start) / (end - start), 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}
#ifdef USE_IMGUI
	constexpr const char* kPreviewSounds[] = { "decision.wav", "pause.wav", "slip.wav" };
#endif
}

void GameScene::BeginPreload() {
	std::vector<std::string> paths;
	auto* models = ModelManager::GetInstance();
	for (std::size_t i = 0; const char* path = Stage::GetModelPath(i); ++i) {
		if (!models->IsLoaded(path)) { paths.emplace_back(path); }
	}
	if (!models->IsLoaded("playerBullet/playerBullet.obj")) {
		paths.emplace_back("playerBullet/playerBullet.obj");
	}
	preloadJob_ = std::async(std::launch::async, [paths = std::move(paths)]() mutable {
		const auto start = std::chrono::steady_clock::now();
		// WICを使う画像もあるため、このスレッドでCOMを初期化する。
		struct ComScope {
			HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
			~ComScope() { if (SUCCEEDED(result)) { CoUninitialize(); } }
		} com;

		PreparedResources ready;
		EnemyData data;
		std::string error;
		if (EnemyDataLoader::LoadFromFile("resources/data/enemy/basic_virus.enemy.json", data, error)) {
			paths.push_back(data.modelName);
		}
		std::unordered_set<std::string> decodedTextures;
		const auto decode = [&](const std::string& path) {
			if (path.empty() || !decodedTextures.insert(path).second) { return; }
			DirectX::ScratchImage image;
			if (TextureManager::DecodeTexture(path, image)) {
				ready.textures.emplace_back(path, std::move(image));
			}
		};

		decode(kGameSkybox);
		for (const auto& path : paths) {
			auto model = Model::LoadObjFile("resources/obj", path);
			decode(model.material_.textureFilePath_);
			for (const auto& mesh : model.submeshes_) { decode(mesh.material_.textureFilePath_); }
			ready.models.emplace_back(path, std::move(model));
		}
		ready.bgm = AudioManager::LoadWaveFile(std::string("resources/audio/") + kGameBgm);
		ready.skyboxShaders = Skybox::CompileShaders();
		ready.particleShaders = ParticleManager::CompileShaders();
		const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
		Logger::Log("[Game] Background resource preparation: " + std::to_string(ms.count()) + " ms\n");
		return ready;
	});
}

bool GameScene::PreloadNextResource() {
	if (preloadJob_.valid()) {
		if (preloadJob_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
			return false;
		}
		try {
			preparedResources_ = preloadJob_.get();
		} catch (const std::exception& error) {
			// 先読み失敗時は通常のシーン初期化に委ねる。
			Logger::Log(std::string("[Game] Background preload failed: ") + error.what() + "\n");
			return true;
		}
		AudioManager::GetInstance()->RegisterPreparedSound(kGameBgm, std::move(preparedResources_.bgm));
	}

	// GPU登録だけはコマンドリストを所有する描画スレッドで行う。
	if (!preparedResources_.textures.empty()) {
		auto& [path, image] = preparedResources_.textures.back();
		TextureManager::GetInstance()->RegisterPreparedTexture(path, image);
		preparedResources_.textures.pop_back();
		return false;
	}
	if (!preparedResources_.models.empty()) {
		auto& [path, model] = preparedResources_.models.back();
		ModelManager::GetInstance()->RegisterPreparedModel(path, std::move(model), dxCommon_);
		preparedResources_.models.pop_back();
		return false;
	}
	if (pipelineStep_ == 0) {
		skybox_.Initialize(dxCommon_, srvManager_, kGameSkybox, true, &preparedResources_.skyboxShaders);
		skyboxPrepared_ = true;
		++pipelineStep_;
		return false;
	}
	if (pipelineStep_ == 1) {
		ParticleManager::GetInstance()->Initialize(dxCommon_, srvManager_, nullptr, &preparedResources_.particleShaders);
		preparedResources_ = {};
		++pipelineStep_;
	}
	return true;
}

void GameScene::Initialize() {
	const auto start = std::chrono::steady_clock::now();
	/// ──────────────── NULLチェック ────────────────
	assert(this != nullptr && "this is nullptr in GameScene::Initialize");
	assert(dxCommon_ != nullptr && "dxCommon is nullptr in GameScene::Initialize");

	/// ──────────────── 各種初期化処理 ───────────────
	InitializeObjects();
	objectSettings_.Initialize(player_.get(), stage_.get());
	gameUi_.Initialize(dxCommon_);
	gameUi_.SetPlayer(player_.get());
	InitializeCamera();

	// 体内の遠景を読み込み、シーンのカメラに合わせて描画する。
	if (!skyboxPrepared_) {
		skybox_.Initialize(dxCommon_, srvManager_, kGameSkybox, true);
	}
	skybox_.SetCamera(TKM::CameraManager::GetInstance()->GetMainCamera());
	skybox_.SetCameraParallax(true);
	skybox_.SetNeuralNetworkEnabled(true);
	skybox_.InitializeSettings("resources/data/gameSkybox.json");
	UpdateActiveCamera();
	player_->RefreshDrawPose();
	stage_->Update(0.0f);
	InitializeEnemies(); // カメラの描画距離を確定してから敵を生成する
	objectSettings_.RegisterEnemy(enemyManager_.get());
	collisionSettings_.Initialize(player_.get());
	collisionSettings_.SyncEnemies(enemyManager_.get());

	/// ──────────────── パーティクル初期化 ───────────────
	auto particleManager = TKM::ParticleManager::GetInstance();
	particleManager->Initialize(dxCommon_, srvManager_, TKM::CameraManager::GetInstance()->GetMainCamera());
	// ミッション表示中は演出やBGMの再生も開始しない。
	auto* audio = AudioManager::GetInstance();
	audio->LoadSound(kGameBgm);

	// 初回の演出中にテクスチャの読み込みや描画用バッファの確保を行わない。
	auto* effects = ParticleEffects::GetInstance();
	for (const auto* name : { kEnemyHitEffect, kEnemyDefeatEffect, kEnemyDefeatRingEffect, kArrivalImpactEffect, kArrivalTrailEffect }) {
		if (!effects->Preload(name)) {
			Logger::Log(std::string("[Game] Could not preload particle effect ") + name
				+ ": " + effects->GetLastError() + "\n");
		}
	}

	for (const auto* name : kDestinationEffects) {
		if (!effects->Preload(name)) {
			Logger::Log(std::string("[Game] Could not preload particle effect ") + name
				+ ": " + effects->GetLastError() + "\n");
		}
	}
	destinationSwarmStarted_ = false;
	showingMission_ = false;
	waitForStartKeyRelease_ = false;
	missionOverlay_.Initialize(dxCommon_);

	// 保存データ・追従設定まで反映された位置と視点を、着地先として退避する。
	const auto* mainCamera = TKM::CameraManager::GetInstance()->GetMainCamera();
	arrival_ = { player_->GetPos(), player_->GetRotation(), player_->GetScale(),
		mainCamera->GetTranslate(), mainCamera->GetRotate(), mainCamera->GetFovY() };
	UpdateArrival(0.0f);
#ifdef USE_IMGUI
	for (const char* sound : kPreviewSounds) {
		audio->LoadSound(sound);
	}
#endif
	const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
	Logger::Log("[Game] Scene initialization at transition: " + std::to_string(ms.count()) + " ms\n");
}

void GameScene::Finalize() {
	/// ──────────────── 当たり判定設定終了 ───────────────
	collisionSettings_.Finalize();

	/// ──────────────── オブジェクト設定終了 ───────────────
	objectSettings_.Finalize();
	stage_.reset();

	/// ──────── 敵の終了処理 ────────
	if (enemyManager_) {
		enemyManager_->Clear();
		enemyManager_.reset();
	}

	/// ──────────────── スプライト設定終了 ───────────────
	gameUi_.Finalize();

	/// ──────────────── 各種終了処理 ───────────────
	TextureManager::GetInstance()->Finalize();
	AudioManager::GetInstance()->Finalize();
	ModelManager::GetInstance()->Finalize();

	/// ──────────────── パーティクルの終了 ───────────────
	ParticleManager::GetInstance()->ClearAllGroups();
}

void GameScene::Update() {
	const float deltaTime = TKM::DeltaTimeManager::GetInstance()->GetDeltaTime();
	auto* input = TKM::Input::GetInstance();
	if (arrival_.active) {
		// 遷移が開くまでは最初の構図を見せ、落下と着地を見切れさせない。
		UpdateArrival(sceneManager_ && sceneManager_->IsTransitioning() ? 0.0f : deltaTime);
		return;
	}
	if (showingMission_) {
		if (!missionOverlay_.IsDismissing() && input
			&& (!sceneManager_ || !sceneManager_->IsTransitioning()) && input->TriggerKey(DIK_SPACE)) {
			missionOverlay_.BeginDismiss();
		}
		missionOverlay_.Update(deltaTime);
		if (!missionOverlay_.IsDismissed()) {
			return;
		}

		showingMission_ = false;
		waitForStartKeyRelease_ = true;
		ParticleEffects::GetInstance()->Play("player_aura", player_->GetPos());
		AudioManager::GetInstance()->PlaySound(kGameBgm, 1.0f, true);
	}
	// 閉じる操作の押しっぱなしを射撃に引き継がない。
	if (waitForStartKeyRelease_ && input && !input->PushKey(DIK_SPACE)) {
		waitForStartKeyRelease_ = false;
	}

#ifdef USE_IMGUI
	// 描画用行列を作る前に、追従設定とデバッグカメラ切り替えを反映する
	ImGuiDebug();
#endif

	// 前フレームの移動で分岐口を抜けていたら、カメラの描画距離を決める前に入れ替える。
	if (stage_ && player_ && player_->GetObject3d()) {
		// 生きている敵を消した区間に取り残さないよう、最初の戦闘を終えてから入れ替える。
		const bool enemiesRemain = enemyManager_ && std::any_of(
			enemyManager_->GetEnemies().begin(), enemyManager_->GetEnemies().end(),
			[](const auto& enemy) { return enemy && enemy->IsAlive(); });
		if (!enemiesRemain) {
			stage_->AdvanceRoute(player_->GetPos(), player_->GetObject3d()->GetWorldBoundsSize());
		}
	}

	// 目的地がルートに追加されたフレームに、壁の向こうで放出を始める。
	if (const auto swarm = stage_->GetDestinationSwarmPosition()) {
		auto* effects = ParticleEffects::GetInstance();
		for (const auto* name : kDestinationEffects) {
			if (destinationSwarmStarted_) {
				effects->SetPosition(name, *swarm);
			} else if (!effects->Play(name, *swarm)) {
				Logger::Log(std::string("[Game] Could not play particle effect ") + name
					+ ": " + effects->GetLastError() + "\n");
			}
		}
		destinationSwarmStarted_ = true;
	}

	/// ──────────────── カメラ更新 ───────────────
	UpdateActiveCamera();
	skybox_.UpdateRotation(deltaTime);

	/// ──────────────── 3Dオブジェクト更新 ───────────────
	// Player内で移動→追従カメラ行列→オブジェクト行列の順に更新する
	if (player_) {
		player_->Update(stage_.get(), !waitForStartKeyRelease_);
		// 移動後の位置を渡し、次に生まれる粒子をPlayerの位置から発生させる。
		TKM::ParticleEffects::GetInstance()->SetPosition("player_aura", player_->GetPos());
	}

	if (stage_) {
		stage_->Update(deltaTime);
	}

	/// ──────── 敵更新 ────────
	if (enemyManager_ && player_) {
		enemyManager_->Update(deltaTime, player_->GetPos());
	}
	collisionSettings_.SyncEnemies(enemyManager_.get());

	/// ──────── 当たり判定更新 & ダメージ処理 ────────
	auto* collisionManager = TKM::CollisionManager::GetInstance();
	collisionManager->Update();

	if (player_ && enemyManager_ && !enemyManager_->GetEnemies().empty()) {
		if (collisionSettings_.HasPlayerEnemyContact()) {
			player_->Damage(1);
		}

		// 2. プレイヤーの弾 vs 敵の当たり判定
		const auto& bullets = player_->GetBullets();
		const auto& enemies = enemyManager_->GetEnemies();

		for (const auto& bullet : bullets) {
			if (!bullet || !bullet->IsAlive()) {
				continue;
			}

			const Vector3& bPos = bullet->GetPos();

			for (const auto& enemy : enemies) {
				if (!enemy || !enemy->IsAlive()) {
					continue;
				}

				if (bullet->IntersectsSphere(enemy->GetPosition(), enemy->GetCollisionRadius())) {
					enemy->TakeDamage(1);
					auto* effects = ParticleEffects::GetInstance();
					if (enemy->IsAlive()) {
						effects->Play(kEnemyHitEffect, bPos);
					} else {
						effects->Play(kEnemyDefeatEffect, bPos);
						effects->Play(kEnemyDefeatRingEffect, bPos);
					}
					bullet->OnHit();
					break; // 1発の弾が複数の敵に同時ヒットしないように抜ける
				}
			}
		}
	}
	// 命中フレームから粒子を表示する。
	TKM::ParticleManager::GetInstance()->Update();

	// 命中したフレームのHPと、追従更新後のカメラを反映する。
	gameUi_.Update(deltaTime);
	gameUi_.UpdateEnemyHpGauges(enemyManager_.get(), TKM::CameraManager::GetInstance()->GetActiveCamera());
	CheckGameResult();
}

void GameScene::UpdateArrival(float deltaTime) {
	const float previousTime = arrival_.elapsed;
	arrival_.elapsed = (std::min)(previousTime + deltaTime, kArrivalDuration);
	const float time = arrival_.elapsed;
	const auto fallingPosition = [this](float t) {
		const float progress = std::clamp(t / kTouchdownTime, 0.0f, 1.0f);
		const float drop = progress * (0.14f + 0.86f * progress);
		const float drift = 1.0f - SmoothProgress(t, 0.0f, kTouchdownTime - 0.12f);
		return arrival_.spawnPosition + Vector3{ -8.0f * drift, kFallHeight * (1.0f - drop), 11.0f * drift };
	};
	const float remaining = 1.0f - SmoothProgress(time, 0.45f, kTouchdownTime);
	const float brace = SmoothProgress(time, 1.08f, 1.47f)
		* (1.0f - SmoothProgress(time, kTouchdownTime + 0.15f, kTouchdownTime + 0.53f));
	const float compression = SmoothProgress(time, kTouchdownTime, kTouchdownTime + 0.075f)
		* (1.0f - SmoothProgress(time, kTouchdownTime + 0.15f, kTouchdownTime + 0.69f));
	const float relief = SmoothProgress(time, kTouchdownTime + 0.40f, kTouchdownTime + 0.63f)
		* (1.0f - SmoothProgress(time, kTouchdownTime + 0.65f, kTouchdownTime + 0.91f));

	const Vector3 position = fallingPosition(time);
	Vector3 rotation = arrival_.spawnRotation;
	rotation.x += (0.34f + 0.14f * std::sin(time * 5.0f)) * remaining;
	rotation.y -= 0.87f * remaining;
	rotation.z += 0.36f * remaining * std::cos(time * 4.8f);
	player_->SetPos(position);
	player_->SetRotation(rotation);
	const Player::ArrivalPose pose{ remaining, brace, compression - 0.13f * relief, time };

	// 最初は着地点から見上げ、画面上から入った自機が足を伸ばすところで低い視点へ切り返す。
	const Vector3 landing = arrival_.spawnPosition;
	const float tracking = SmoothProgress(time, 0.10f, 0.56f);
	const float lowerView = SmoothProgress(time, 0.59f, 1.46f);
	const Vector3 openingEye = landing + Vector3{ 18.0f, 11.0f, -23.0f };
	const Vector3 trackingEye = position + Vector3{ 17.0f, -5.5f, -22.0f };
	const Vector3 landingEye = landing + Vector3{ 12.1f, 3.4f, -15.8f };
	Vector3 eye = MyMath::Vector3Lerp(openingEye, trackingEye, tracking);
	eye = MyMath::Vector3Lerp(eye, landingEye, lowerView);
	Vector3 focus = MyMath::Vector3Lerp(landing + Vector3{ -5.0f, 28.0f, 5.5f },
		position + Vector3{ 0.0f, 1.2f, 0.0f }, tracking);
	focus = MyMath::Vector3Lerp(focus, landing + Vector3{ 0.0f, 0.65f, 0.0f }, lowerView);
	const float shakeTime = (std::max)(0.0f, time - kTouchdownTime);
	const float shake = std::sin(shakeTime * 37.0f) *
		(1.0f - SmoothProgress(shakeTime, 0.0f, 0.28f));
	eye.y -= 0.52f * shake;
	focus.y -= 0.32f * compression;

	// 着地を見せてからカメラを引き、通常視点と同じ位置・向きに接続する。
	const float settle = SmoothProgress(time, kTouchdownTime + 0.64f, kArrivalDuration);
	const Vector3 direction = focus - eye;
	Vector3 cameraRotation{
		-std::atan2(direction.y, std::hypot(direction.x, direction.z)),
		std::atan2(direction.x, direction.z),
		-0.10f * tracking * (1.0f - lowerView) + 0.025f * shake
	};
	constexpr float kFullTurn = 6.28318530718f;
	cameraRotation.y += std::remainder(arrival_.cameraRotation.y - cameraRotation.y, kFullTurn) * settle;
	cameraRotation.x = MyMath::Lerp(cameraRotation.x, arrival_.cameraRotation.x, settle);
	cameraRotation.z = MyMath::Lerp(cameraRotation.z, arrival_.cameraRotation.z, settle);
	auto* camera = TKM::CameraManager::GetInstance()->GetMainCamera();
	camera->SetTranslate(MyMath::Vector3Lerp(eye, arrival_.cameraPosition, settle));
	camera->SetRotate(time >= kArrivalDuration ? arrival_.cameraRotation : cameraRotation);
	camera->SetFovY(MyMath::Lerp(MyMath::Lerp(0.69f, 0.54f, lowerView), arrival_.cameraFov, settle));
	UpdateActiveCamera();
	player_->RefreshDrawPose(0.0f, 0.0f, &pose);
	stage_->Update(0.0f);
	skybox_.UpdateRotation(deltaTime);

	// 時間間隔で軌跡を打つので、フレームレートで粒子の密度が変わらない。
	auto* effects = ParticleEffects::GetInstance();
	const int trailFirst = static_cast<int>(previousTime / kTrailInterval) + 1;
	const int trailLast = static_cast<int>((std::min)(time, kTouchdownTime - 0.10f) / kTrailInterval);
	for (int sample = trailFirst; sample <= trailLast; ++sample) {
		effects->Play(kArrivalTrailEffect, fallingPosition(sample * kTrailInterval) + Vector3{ 0.0f, 2.6f, 0.0f });
	}
	if (previousTime < kTouchdownTime && time >= kTouchdownTime) {
		constexpr float kBootSoleLocalY = -3.0f;
		const Vector3 impact = landing + Vector3{ 0.0f, kBootSoleLocalY * arrival_.spawnScale.y + 0.12f, 0.0f };
		effects->Play(kArrivalImpactEffect, impact);
	}
	TKM::ParticleManager::GetInstance()->Update(deltaTime);

	if (time >= kArrivalDuration) {
		player_->RefreshDrawPose();
		arrival_.active = false;
		showingMission_ = true;
	}
}

void GameScene::CheckGameResult() {
	if (!sceneManager_ || !player_ || sceneManager_->IsTransitioning()) {
		return;
	}

	// 同じフレームに出口へ着いても、HPが尽きた場合はゲームオーバーを優先する。
	if (player_->GetHp() <= 0) {
		sceneManager_->ChangeScene("GAMEOVER", SceneTransition::Type::Infection);
		return;
	}

	if (!stage_ || !enemyManager_ || !stage_->HasReachedDestination(player_->GetPos())) {
		return;
	}

	const auto& enemies = enemyManager_->GetEnemies();
	const bool hasLivingEnemy = std::any_of(enemies.begin(), enemies.end(), [](const auto& enemy) {
		return enemy && enemy->IsAlive();
	});
	if (!hasLivingEnemy) {
		sceneManager_->ChangeScene(
			std::make_unique<GameClearScene>(dxCommon_, srvManager_, enemyManager_->GetDefeatedCount()),
			SceneTransition::Type::Purification);
	}
}

void GameScene::Draw() {
	DrawBack();
	Draw3D();
	DrawSprite();
}

void GameScene::Draw3D() {
	/// ──────────────── 3Dオブジェクト描画 ───────────────
	Object3dCommon::GetInstance()->DrawSetCommon();

	if (stage_) {
		stage_->Draw(dxCommon_);
#ifdef _DEBUG
		if (!arrival_.active) { stage_->AddCollisionDebugLines(); }
#endif
	}

	if (player_) {
		player_->Draw(dxCommon_);
	}

	/// ──────── 敵描画 ────────
	if (enemyManager_) {
		enemyManager_->Draw();

#ifdef USE_IMGUI
		// JSONのcollisionRadiusを球形のデバッグラインで表示する。
		if (!arrival_.active) { enemyManager_->AddCollisionDebugLines(); }
#endif
	}

	/// ──────────────── パーティクル描画 ───────────────
	ParticleManager::GetInstance()->Draw();
}

void GameScene::DrawSprite() {
	if (arrival_.active) { return; }
	gameUi_.DrawFront();
	if (showingMission_) {
		missionOverlay_.Draw();
	}
}

void GameScene::DrawBack() {
	// 背景スプライトのさらに奥に描画する。
	skybox_.Draw();
	if (!arrival_.active) { gameUi_.DrawBack(); }
}

TKM::Camera* GameScene::UpdateActiveCamera() {
	auto activeCamera = TKM::CameraManager::GetInstance()->Update();

	if (activeCamera) {
		if (stage_) {
			// 描画用の行列を作る前に、道路の奥まで見える描画距離を反映する。
			activeCamera->SetFarClip(stage_->GetRequiredFarClip(*activeCamera));
			activeCamera->Camera::Update();
		}
		skybox_.SetCamera(activeCamera);
		TKM::ParticleManager::GetInstance()->SetCamera(activeCamera);

		player_->SetCamera(activeCamera); // プレイヤーにカメラを設定
		if (enemyManager_) {
			enemyManager_->SetCamera(activeCamera);
		}
		if (stage_) {
			stage_->SetCamera(activeCamera);
		}
	}

	return activeCamera;
}

// *-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*
// 3Dオブジェクトを作成し、初期化する
// *-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*
void GameScene::InitializeObjects() {

	stage_ = std::make_unique<Stage>();
	stage_->Initialize(dxCommon_);

	// プレイヤー生成・初期化
	player_ = std::make_unique<Player>();
	player_->Initialize(dxCommon_);
}

// *-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*-*
// カメラを作成し、各オブジェクトに適用する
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

	/// ───────────────── Objectカメラ設定 ───────────────
	if (player_) {
		player_->SetCamera(mainCamera);
		if (mainCamera) {
			player_->SetFollowCamera(mainCamera, mainCamera->GetTranslate());
		}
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

		// ──────────────── プレイヤー編集・HP確認 ───────────────
		ImGui::Begin("Player");
		player_->ImGuiDebug();
		ImGui::End();

	}

	// ──────────────── オブジェクト編集 ───────────────
	objectSettings_.ImGuiDebug();
	skybox_.ImGuiUpdate();
	gameUi_.ImGuiThermometer();

#endif
}

void GameScene::ImGuiAudioControlsExtra() {
#ifdef USE_IMGUI
	auto* audio = AudioManager::GetInstance();
	float bgmVolume = audio->GetSoundVolume(kGameBgm);
	if (ImGui::SliderFloat("BGM音量", &bgmVolume, 0.0f, 1.0f, "%.2f")) {
		audio->SetSoundVolume(kGameBgm, bgmVolume);
	}

	ImGui::SeparatorText("SE音量・試聴");
	for (const char* sound : kPreviewSounds) {
		ImGui::PushID(sound);
		float volume = audio->GetSoundVolume(sound);
		if (ImGui::SliderFloat(sound, &volume, 0.0f, 1.0f, "%.2f")) {
			audio->SetSoundVolume(sound, volume);
		}
		ImGui::SameLine();
		if (ImGui::Button("再生")) {
			// 同じSEを連打したときは頭から再生する。
			audio->StopSound(sound);
			audio->PlaySound(sound);
		}
		ImGui::PopID();
	}
#endif
}

void GameScene::InitializeEnemies() {
	// カメラ初期化後に、敵データの読み込みとEnemyManagerの準備を行う。
	TKM::Camera* mainCamera = TKM::CameraManager::GetInstance()->GetMainCamera();
	if (!mainCamera) {
		Logger::Log("[Enemy] Main camera is null.\n");
		return;
	}

	enemyManager_ = std::make_unique<EnemyManager>();
	std::string errorMessage;
	if (!enemyManager_->Initialize(
		dxCommon_,
		mainCamera,
		"resources/data/enemy",
		errorMessage
	)) {
		Logger::Log("[Enemy] Failed to initialize enemy manager.\n" + errorMessage + "\n");
		enemyManager_.reset();
		return;
	}

	const auto* road = stage_ ? stage_->GetRoadObject() : nullptr;
	if (!road || !player_) {
		return;
	}

	// 道路のローカル座標で配置し、保存したステージの変形を反映する。
	const auto roadWorld = MyMath::MakeAffineMatrix(road->GetScale(), road->GetRotate(), road->GetTranslate());
	constexpr Vector3 kVirusSpawns[] = {
		{ -1.65f, 0.0f, -2.10f },
		{ 1.32f, 0.0f, -0.95f },
		{ -0.72f, 0.0f, 0.35f },
		{ 1.05f, 0.0f, 1.90f },
		{ -1.35f, 0.0f, 3.50f },
	};

	for (const auto& spawn : kVirusSpawns) {
		Vector3 position = MyMath::Transform(spawn, roadWorld);
		// 浮遊する敵はプレイヤーの射撃と同じ高さを基準にする。
		position.y = player_->GetPos().y;
		if (!enemyManager_->Spawn("BasicVirus", position, errorMessage)) {
			Logger::Log("[Enemy] Failed to spawn BasicVirus.\n" + errorMessage + "\n");
		}
	}
}
