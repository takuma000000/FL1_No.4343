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
#include "CsvReader.h"
#include "Enemy.h"
#include "AudioManager.h"
#include "SpriteCommon.h"
#include "WindowsAPI.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

using namespace TKM;

namespace {
	constexpr float kMissionLoopTime = 4.0f;
	constexpr Vector2 kMissionTargets[] = {
		{ 460.0f, 289.0f }, { 552.0f, 363.0f }, { 644.0f, 287.0f },
		{ 744.0f, 361.0f }, { 834.0f, 295.0f }
	};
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
	// プレーンによるルート表示は一時停止。
	// if (!InitializeRouteMaps()) {
	// 	Logger::Log("[Game] Failed to initialize route maps.\n");
	// }
	UpdateActiveCamera();
	player_->RefreshDrawPose();
	stage_->Update();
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
	missionPanel_.SetEditorEnabled(false);
	missionPanel_.Initialize(TKM::SpriteCommon::GetInstance(), dxCommon_,
		"resources/texture/instructions/mission.png");
	missionPanel_.SetAnchorPoint({ 0.5f, 0.5f });
	const Vector2 screenSize{
		static_cast<float>(TKM::WindowsAPI::GetClientWidth()),
		static_cast<float>(TKM::WindowsAPI::GetClientHeight())
	};
	missionPanel_.SetAutoAdjustTextureSize(false);
	missionPanel_.SetTextureSize({ 1280.0f, 720.0f });
	missionPanel_.SetSize(screenSize);
	missionPanel_.SetPosition({ screenSize.x * 0.5f, screenSize.y * 0.5f });
	missionPanel_.Update();
	missionTime_ = 0.0f;
	const auto initMissionSprite = [&](TKM::Sprite& sprite, const char* texture, Vector2 textureSize) {
		sprite.SetEditorEnabled(false);
		sprite.Initialize(TKM::SpriteCommon::GetInstance(), dxCommon_, texture);
		sprite.SetAnchorPoint({ 0.5f, 0.5f });
		sprite.SetAutoAdjustTextureSize(false);
		sprite.SetTextureSize(textureSize);
	};
	initMissionSprite(missionRoute_, "resources/texture/instructions/mission_route.png", { 780.0f, 260.0f });
	missionRoute_.SetSize({ 780.0f * screenSize.x / 1280.0f, 260.0f * screenSize.y / 720.0f });
	missionRoute_.SetPosition({ screenSize.x * 0.5f, screenSize.y * 325.0f / 720.0f });
	missionRoute_.Update();
	initMissionSprite(missionPlayer_, "./resources/texture/instructions/player.png", { 192.0f, 192.0f });
	initMissionSprite(missionShot_, "./resources/texture/instructions/shot.png", { 128.0f, 48.0f });
	for (auto& virus : missionViruses_) {
		initMissionSprite(virus, "./resources/texture/instructions/virus.png", { 192.0f, 192.0f });
	}
	UpdateMissionAnimation(0.0f);
#ifdef USE_IMGUI
	for (const char* sound : kPreviewSounds) {
		audio->LoadSound(sound);
	}
#endif
}

void GameScene::Finalize() {
	for (auto& routeMap : routeMapObjects_) {
		routeMap.reset();
	}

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
		if (!input || (sceneManager_ && sceneManager_->IsTransitioning()) || !input->TriggerKey(DIK_SPACE)) {
			UpdateMissionAnimation(deltaTime);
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

	/// ──────────────── カメラ更新 ───────────────
	UpdateActiveCamera();
	skybox_.UpdateRotation(deltaTime);

	/// ──────────────── 移動によるルート選択更新 ───────────────
	// UpdateRouteSelection();

	/// ──────────────── 3Dオブジェクト更新 ───────────────
	// Player内で移動→追従カメラ行列→オブジェクト行列の順に更新する
	if (player_) {
		player_->Update(stage_.get(), !waitForStartKeyRelease_);
		// 移動後の位置を渡し、次に生まれる粒子をPlayerの位置から発生させる。
		TKM::ParticleEffects::GetInstance()->SetPosition("player_aura", player_->GetPos());
	}

	/// ──────────────── ルートマップ更新 ───────────────
	for (auto& routeMap : routeMapObjects_) {
		if (routeMap) {
			routeMap->Update();
		}
	}

	if (stage_) {
		stage_->Update();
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
			const float bRad = bullet->GetRadius();

			for (const auto& enemy : enemies) {
				if (!enemy || !enemy->IsAlive()) {
					continue;
				}

				const Vector3& ePos = enemy->GetPosition();
				const float eRad = enemy->GetCollisionRadius();

				// 各軸の距離が（弾の半径 + 敵の半径）以内なら命中
				const bool isHit =
					(std::abs(bPos.x - ePos.x) <= (bRad + eRad)) &&
					(std::abs(bPos.y - ePos.y) <= (bRad + eRad)) &&
					(std::abs(bPos.z - ePos.z) <= (bRad + eRad));

				if (isHit) {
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

	if (!stage_ || !enemyManager_ || !stage_->HasPassedEnd(player_->GetPos())) {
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

	// 現在マップと左右の次マップを描画
	for (auto& routeMap : routeMapObjects_) {
		if (routeMap) {
			routeMap->Draw(dxCommon_);
		}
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

void GameScene::UpdateMissionAnimation(float deltaTime) {
	if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
		missionTime_ = std::fmod(missionTime_ + deltaTime, kMissionLoopTime);
	}
	const float t = missionTime_ / kMissionLoopTime;
	const Vector2 scale{ missionPanel_.GetSize().x / 1280.0f, missionPanel_.GetSize().y / 720.0f };
	const auto pose = [&](TKM::Sprite& sprite, Vector2 position, Vector2 size, float alpha) {
		sprite.SetPosition({ position.x * scale.x, position.y * scale.y });
		sprite.SetSize({ size.x * scale.x, size.y * scale.y });
		sprite.SetColor({ 1.0f, 1.0f, 1.0f, alpha });
		sprite.Update();
	};
	const Vector2 player{
		std::lerp(332.0f, 961.0f, std::clamp((t - 0.06f) / 0.88f, 0.0f, 1.0f)),
		325.0f + 14.0f * std::sin(t * 18.0f)
	};
	const float loopAlpha = (std::min)(std::clamp(t / 0.05f, 0.0f, 1.0f),
		std::clamp((1.0f - t) / 0.055f, 0.0f, 1.0f));
	pose(missionPlayer_, player, { 62.0f, 62.0f }, loopAlpha);
	Vector2 shotPos{};
	float shotAlpha = 0.0f;
	for (std::size_t i = 0; i < missionViruses_.size(); ++i) {
		const auto& target = kMissionTargets[i];
		const float age = t - (0.20f + 0.12f * static_cast<float>(i));
		const float burst = std::clamp(age / 0.09f, 0.0f, 1.0f);
		const float size = 49.0f + std::sin(t * 22.0f + static_cast<float>(i)) * 4.0f + burst * 28.0f;
		pose(missionViruses_[i], target, { size, size }, (1.0f - burst) * loopAlpha);
		if (age >= -0.08f && age < 0.0f) {
			const float progress = (age + 0.08f) / 0.08f;
			shotPos = { std::lerp(player.x + 15.0f, target.x, progress),
				std::lerp(player.y, target.y, progress) };
			missionShot_.SetRotation(std::atan2(target.y - player.y, target.x - player.x - 15.0f));
			shotAlpha = loopAlpha;
		}
	}
	pose(missionShot_, shotPos, { 45.0f, 13.0f }, shotAlpha);
}

void GameScene::DrawSprite() {
	gameUi_.DrawFront();
	if (showingMission_) {
		TKM::SpriteCommon::GetInstance()->DrawSetCommon();
		missionPanel_.Draw();
		missionRoute_.Draw();
		for (auto& virus : missionViruses_) {
			virus.Draw();
		}
		missionPlayer_.Draw();
		missionShot_.Draw();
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
void GameScene::UpdateRouteSelection() {
	if (!player_ || routeAdvanced_) {
		return;
	}

	const Vector3 position = player_->GetPos() - currentMapWorldOffset_;
	if (position.z < 20.0f) {
		return;
	}

	if (position.x < -12.5f) {
		AdvanceRouteMap(true);
	} else if (position.x > 12.5f) {
		AdvanceRouteMap(false);
	}
}

bool GameScene::InitializeRouteMaps() {
	return LoadRouteMapSet("resources/data/maps/Start.csv", { 0.0f, 0.0f, 0.0f });
}

bool GameScene::LoadRouteMapSet(
	const std::string& currentMapCsv,
	const Vector3& currentMapWorldOffset
) {
	std::vector<std::vector<std::string>> currentRows;
	if (!TKM::CsvReader::ReadFile(currentMapCsv.c_str(), currentRows) || currentRows.empty()) {
		Logger::Log("[Game] Could not read current route map CSV: " + currentMapCsv + "\n");
		return false;
	}

	const auto& routeRow = currentRows.front();
	if (routeRow.size() < 9 || routeRow[0] != "MAP") {
		Logger::Log("[Game] Invalid route map CSV header: " + currentMapCsv + "\n");
		return false;
	}

	leftRouteMapCsv_ = routeRow[1].empty()
		? ""
		: "resources/data/maps/" + routeRow[1];
	rightRouteMapCsv_ = routeRow[2].empty()
		? ""
		: "resources/data/maps/" + routeRow[2];

	currentMapWorldOffset_ = currentMapWorldOffset;
	leftRouteMapOffset_ = {
		currentMapWorldOffset_.x + std::strtof(routeRow[3].c_str(), nullptr),
		currentMapWorldOffset_.y + std::strtof(routeRow[4].c_str(), nullptr),
		currentMapWorldOffset_.z + std::strtof(routeRow[5].c_str(), nullptr)
	};
	rightRouteMapOffset_ = {
		currentMapWorldOffset_.x + std::strtof(routeRow[6].c_str(), nullptr),
		currentMapWorldOffset_.y + std::strtof(routeRow[7].c_str(), nullptr),
		currentMapWorldOffset_.z + std::strtof(routeRow[8].c_str(), nullptr)
	};

	routeMapObjects_.clear();
	currentRouteMapCsv_ = currentMapCsv;

	std::vector<std::unique_ptr<TKM::Object3d>> currentObjects;
	std::vector<std::unique_ptr<TKM::Object3d>> leftObjects;
	std::vector<std::unique_ptr<TKM::Object3d>> rightObjects;

	const bool currentLoaded = LoadRouteMapObjects(currentMapCsv, currentMapWorldOffset_, currentObjects);
	const bool leftLoaded = leftRouteMapCsv_.empty() || LoadRouteMapObjects(leftRouteMapCsv_, leftRouteMapOffset_, leftObjects);
	const bool rightLoaded = rightRouteMapCsv_.empty() || LoadRouteMapObjects(rightRouteMapCsv_, rightRouteMapOffset_, rightObjects);

	if (!currentLoaded) {
		return false;
	}

	for (auto& object : currentObjects) routeMapObjects_.push_back(std::move(object));
	if (leftLoaded) {
		for (auto& object : leftObjects) routeMapObjects_.push_back(std::move(object));
	}
	if (rightLoaded) {
		for (auto& object : rightObjects) routeMapObjects_.push_back(std::move(object));
	}

	routeAdvanced_ = false;
	return true;
}

bool GameScene::LoadRouteMapObjects(
	const std::string& mapCsv,
	const Vector3& basePosition,
	std::vector<std::unique_ptr<TKM::Object3d>>& objects
) {
	std::vector<std::vector<std::string>> rows;
	if (!TKM::CsvReader::ReadFile(mapCsv.c_str(), rows)) {
		Logger::Log("[Game] Could not read route map CSV: " + mapCsv + "\n");
		return false;
	}

	for (std::size_t i = 1; i < rows.size(); ++i) {
		const auto& row = rows[i];
		if (row.size() < 7 || row[0].empty()) {
			continue;
		}

		auto object = std::make_unique<TKM::Object3d>();
		object->Initialize(TKM::Object3dCommon::GetInstance(), dxCommon_);
		object->SetModel(row[0]);
		object->SetTranslate({
			basePosition.x + std::strtof(row[1].c_str(), nullptr),
			basePosition.y + std::strtof(row[2].c_str(), nullptr),
			basePosition.z + std::strtof(row[3].c_str(), nullptr)
			});
		object->SetScale({
			std::strtof(row[4].c_str(), nullptr),
			std::strtof(row[5].c_str(), nullptr),
			std::strtof(row[6].c_str(), nullptr)
			});

		if (auto* mainCamera = TKM::CameraManager::GetInstance()->GetMainCamera()) {
			object->SetCamera(mainCamera);
		}
		objects.push_back(std::move(object));
	}

	return true;
}

void GameScene::AdvanceRouteMap(bool leftRoute) {
	const std::string nextMapCsv = leftRoute
		? leftRouteMapCsv_
		: rightRouteMapCsv_;
	const Vector3 nextMapWorldOffset = leftRoute
		? leftRouteMapOffset_
		: rightRouteMapOffset_;

	if (nextMapCsv.empty()) {
		Logger::Log("[Game] The selected route has no next map.\n");
		return;
	}

	routeAdvanced_ = true;
	if (!LoadRouteMapSet(nextMapCsv, nextMapWorldOffset)) {
		Logger::Log("[Game] Failed to load selected route map.\n");
	}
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
