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

#include <algorithm>
#include <cmath>
#include <fstream>
#include "json.hpp"

using namespace TKM;

namespace {
	constexpr char kEnemyHitEffect[] = "enemy_hit";
	constexpr char kEnemyDefeatEffect[] = "enemy_defeat";
	constexpr char kEnemyDefeatRingEffect[] = "enemy_defeat_ring";
	constexpr char kGameBgm[] = "playBGM.wav";
#ifdef USE_IMGUI
	constexpr const char* kPreviewSounds[] = { "decision.wav", "pause.wav", "slip.wav" };
#endif
}

void GameScene::Initialize() {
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
	skybox_.Initialize(dxCommon_, srvManager_, "resources/skybox/bloodstream.dds", true);
	skybox_.SetCamera(TKM::CameraManager::GetInstance()->GetMainCamera());
	skybox_.SetCameraParallax(true);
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

	// 初回命中でテクスチャの読み込みや描画用バッファの確保を行わない。
	auto* effects = ParticleEffects::GetInstance();
	for (const auto* name : { kEnemyHitEffect, kEnemyDefeatEffect, kEnemyDefeatRingEffect }) {
		if (!effects->Preload(name)) {
			Logger::Log(std::string("[Game] Could not preload particle effect ") + name
				+ ": " + effects->GetLastError() + "\n");
		}
	}

	showingMission_ = true;
	waitForStartKeyRelease_ = false;
	missionOverlay_.Initialize(dxCommon_);
#ifdef USE_IMGUI
	for (const char* sound : kPreviewSounds) {
		audio->LoadSound(sound);
	}
#endif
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
		// 前の区間に敵を取り残さないよう、全滅後に次の区間へ進む。
		const bool enemiesRemain = enemyManager_ && std::any_of(
			enemyManager_->GetEnemies().begin(), enemyManager_->GetEnemies().end(),
			[](const auto& enemy) { return enemy && enemy->IsAlive(); });
		if (!enemiesRemain && stage_->AdvanceRoute(player_->GetPos(), player_->GetObject3d()->GetWorldBoundsSize())) {
			SpawnCurrentWave();
		}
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
		player_->Damage(collisionSettings_.GetContactDamage(*enemyManager_));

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
		stage_->AddCollisionDebugLines();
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
		enemyManager_->AddCollisionDebugLines();
#endif
	}

	/// ──────────────── パーティクル描画 ───────────────
	ParticleManager::GetInstance()->Draw();
}

void GameScene::DrawSprite() {
	gameUi_.DrawFront();
	if (showingMission_) {
		missionOverlay_.Draw();
	}
}

void GameScene::DrawBack() {
	// 背景スプライトのさらに奥に描画する。
	skybox_.Draw();
	gameUi_.DrawBack();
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

	LoadEnemyWaves();
	SpawnCurrentWave();
}

void GameScene::LoadEnemyWaves() {
	using namespace StageRoute;
	constexpr char file[] = "resources/data/enemySpawns.json";
	try {
		std::ifstream input(file);
		const auto config = nlohmann::json::parse(input);
		auto load = [this](const nlohmann::json& groups, Kind kind) {
			Wave wave;
			for (const auto& group : groups.get_ref<const nlohmann::json::array_t&>()) {
				const auto id = group.at("id").get<std::string>();
				const auto count = group.at("count").get<double>();
				const float x = group.at("x").get<float>();
				const float start = group.at("zStart").get<float>();
				const float end = group.at("zEnd").get<float>();
				if (count < 0 || count > 256 || count != std::floor(count) || !(x >= 0 && x <= 1)
					|| !std::isfinite(start) || !std::isfinite(end)) {
					throw std::runtime_error("Invalid spawn group: " + group.dump());
				}
				// 左右どちらを選んでも初回スポーン時にファイルを読み込まずに済むようにする。
				if (count > 0) {
					enemyManager_->PreloadModel(id);
				}
				for (int i = 0; i < count; ++i) {
					const float z = std::lerp(start, end, count == 1 ? 0.0f : i / (static_cast<float>(count) - 1));
					const auto cross = GetCrossSection(kind, z);
					// 二股の手前までに限定し、未選択の道に敵を残さない。
					if (cross.count != 1) {
						throw std::runtime_error("Invalid spawn depth: " + group.dump());
					}
					const auto lane = cross.lanes[0];
					wave.push_back({ id, std::lerp(lane.left, lane.right, x), z });
				}
			}
			return wave;
		};
		initialWave_ = load(config.at("initial"), Kind::Junction);
		destinationWave_ = load(config.at("destination"), Kind::Destination);
		for (size_t i = 0; i < branchWaves_.size(); ++i) {
			const auto& choice = config.at("choices").at(i);
			for (int side = 0; side < 2; ++side) {
				const auto& branch = choice.at(side ? "right" : "left");
				auto& waves = branchWaves_[i][side];
				waves.path = load(branch.at("path"), side ? Kind::Right : Kind::Left);
				if (i + 1 < branchWaves_.size()) {
					waves.junction = load(branch.at("junction"), Kind::Junction);
				}
			}
		}
	} catch (const std::exception& e) {
		Logger::Log(std::string("[Enemy] ") + file + ": " + e.what() + "\n");
	}
}

void GameScene::SpawnCurrentWave() {
	const auto* road = stage_ ? stage_->GetRoadObject() : nullptr;
	if (!road || !player_ || !enemyManager_) {
		return;
	}

	// 道路のローカル座標で配置し、保存したステージの変形を反映する。
	const auto roadWorld = MyMath::MakeAffineMatrix(road->GetScale(), road->GetRotate(), road->GetTranslate());
	const auto& route = stage_->GetRoute();
	const auto& section = route.CurrentSection();
	const Wave* wave = &initialWave_;
	if (section.kind == StageRoute::Kind::Destination) {
		wave = &destinationWave_;
	} else if (route.Choices() > 0) {
		const auto& branch = branchWaves_[route.Choices() - 1][route.Sections()[0].kind == StageRoute::Kind::Right];
		wave = section.kind == StageRoute::Kind::Junction ? &branch.junction : &branch.path;
	}
	std::string errorMessage;
	for (const auto& spawn : *wave) {
		Vector3 position = MyMath::Transform(Vector3{section.x + spawn.x, 0.0f, section.z + spawn.z}, roadWorld);
		// 浮遊する敵はプレイヤーの射撃と同じ高さを基準にする。
		position.y = player_->GetPos().y;
		if (!enemyManager_->Spawn(spawn.id, position, errorMessage)) {
			Logger::Log("[Enemy] Failed to spawn " + spawn.id + ": " + errorMessage + "\n");
		}
	}
}
