#define NOMINMAX
#include "GameScene.h"
#include "CameraManager.h"
#include "ParticleManager.h"
#include "ParticleEffects.h"
#include "DeltaTimeManager.h"
#include "Input.h"
#include "Logger.h"
#include "CollisionManager.h"
#include "CsvReader.h"
#include "Enemy.h"
#include "AudioManager.h"

#include <cmath>
#include <cstdlib>

using namespace TKM;

namespace {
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
	InitializeCamera();

	// 体内の遠景を読み込み、シーンのカメラに合わせて描画する。
	skybox_.Initialize(dxCommon_, srvManager_, "resources/skybox/bloodstream.dds", true);
	skybox_.SetCamera(TKM::CameraManager::GetInstance()->GetMainCamera());
	skybox_.SetCameraParallax(true);
	if (!InitializeRouteMaps()) {
		Logger::Log("[Game] Failed to initialize route maps.\n");
	}
	InitializeEnemies(); // カメラ初期化後に敵を生成する
	objectSettings_.RegisterEnemy(enemyManager_.get());
	const Enemy* enemy = enemyManager_ && !enemyManager_->GetEnemies().empty()
		? enemyManager_->GetEnemies().front().get()
		: nullptr;
	collisionSettings_.Initialize(player_.get(), enemy);

    /// ──────────────── パーティクル初期化 ───────────────
    auto particleManager = TKM::ParticleManager::GetInstance();
    particleManager->Initialize(dxCommon_, srvManager_, TKM::CameraManager::GetInstance()->GetMainCamera());
    // 一度だけ再生を開始する。連続発生の間隔・見た目は保存したJSONに従う。
    auto* effects = TKM::ParticleEffects::GetInstance();
    effects->Play("player_aura", player_->GetPos());

    // GAMEに入ったときにBGMを開始し、シーン終了時のAudioManager::Finalizeで停止する。
    auto* audio = AudioManager::GetInstance();
    audio->PlaySound(kGameBgm, 1.0f, true);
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

#ifdef USE_IMGUI
    // 描画用行列を作る前に、追従設定とデバッグカメラ切り替えを反映する
    ImGuiDebug();
#endif

/// ──────────────── カメラ更新 ───────────────
UpdateActiveCamera();
skybox_.UpdateRotation(deltaTime);

	/// ──────────────── 移動によるルート選択更新 ───────────────
	UpdateRouteSelection();

	/// ──────────────── 3Dオブジェクト更新 ───────────────
	// Player内で移動→追従カメラ行列→オブジェクト行列の順に更新する
	if (player_) {
		player_->Update(stage_.get());
		// 移動後の位置を渡し、次に生まれる粒子をPlayerの位置から発生させる。
		TKM::ParticleEffects::GetInstance()->SetPosition("player_aura", player_->GetPos());
	}

/// ──────────────── ルートマップ更新 ───────────────
for (auto& routeMap : routeMapObjects_) {
    if (routeMap) {
        routeMap->Update();
    }
}

/// ──────────────── スプライト更新 ───────────────
gameUi_.Update();

	if (stage_) {
		stage_->Update();
	}

	/// ──────── 敵更新 ────────
	if (enemyManager_ && player_) {
		const bool hadEnemy = !enemyManager_->GetEnemies().empty();
		enemyManager_->Update(deltaTime, player_->GetPos());
		if (hadEnemy && enemyManager_->GetEnemies().empty()) {
			collisionSettings_.UnregisterEnemy();
		}
	}

/// ──────────────── パーティクル更新 ───────────────
TKM::ParticleManager::GetInstance()->Update();

    /// ──────── 当たり判定更新 & ダメージ処理 ────────
    auto* collisionManager = TKM::CollisionManager::GetInstance();
    collisionManager->Update();

    if (player_ && enemyManager_ && !enemyManager_->GetEnemies().empty()) {
        auto* playerCollider = collisionManager->GetAABBCollider("Player");
        auto* enemyCollider = collisionManager->GetAABBCollider("Enemy");
        if (playerCollider && enemyCollider && playerCollider->IsColliding(*enemyCollider)) {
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
                    bullet->OnHit();
                    break; // 1発の弾が複数の敵に同時ヒットしないように抜ける
                }
            }
        }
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

void GameScene::DrawSprite() {
    gameUi_.DrawFront();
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
    }
    else if (position.x > 12.5f) {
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

constexpr Vector3 kBasicVirusPosition = { -15.0f, 0.0f, 0.0f };

if (!enemyManager_->Spawn("BasicVirus", kBasicVirusPosition, errorMessage)) {
    Logger::Log("[Enemy] Failed to spawn BasicVirus.\n" + errorMessage + "\n");
    return;
}

Logger::Log("[Enemy] BasicVirus spawned successfully.\n");
}
