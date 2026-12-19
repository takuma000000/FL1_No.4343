#pragma once
#include "BaseScene.h"

#include "Object3d.h"
#include "MissionOverlay.h"
#include "ObjectSettings.h"
#include "CollisionSettings.h"
#include "GameUi.h"
#include "SkyBox.h"
#include "../stage/Stage.h"

#include <future>
#include <memory>
#include "AudioManager.h"
#include <string>
#include <vector>

#include "Player.h"
#include "../actor/enemy/EnemyManager.h"

//=============================================================
// GameSceneクラス
// ゲーム本編を管理するシーンクラス。
//=============================================================
class GameScene : public TKM::BaseScene {
public:
	GameScene(TKM::DirectXCommon* dxCommon, TKM::SrvManager* srvManager)
		: dxCommon_(dxCommon),
		srvManager_(srvManager) {}

	~GameScene() = default;

	/// <summary>開始操作を受けたとき、ゲーム用素材のCPU処理を別スレッドで始めます。</summary>
	void BeginPreload();
	/// <summary>完了した素材を1フレームに1件ずつGPUへ登録します。</summary>
	bool PreloadNextResource();

	const char* GetSceneName() const override {
		return "GAME";
	}

	/// <summary>
	/// ゲーム本編シーンを初期化します。
	/// </summary>
	void Initialize() override;
	/// <summary>
	/// ゲーム本編シーンを終了します。
	/// </summary>
	void Finalize() override;
	/// <summary>
	/// ゲーム本編シーンを更新します。
	/// </summary>
	void Update() override;
	/// <summary>
	/// ゲーム本編シーンを描画します。
	/// </summary>
	void Draw() override;
	/// <summary>
	/// ゲーム本編シーンの3Dオブジェクトを描画します。
	/// </summary>
	void Draw3D() override;
	/// <summary>
	/// ゲーム本編シーンのSpriteを描画します。
	/// </summary>
	void DrawSprite() override;
	/// <summary>
	/// ゲーム本編シーンの背景を描画します。
	/// </summary>
	void DrawBack() override;
	/// <summary>
	/// ImGuiでデバッグ表示を行います。
	/// </summary>
	void ImGuiDebug();

	/// <summary>音量ウィンドウにGAMEのSE試聴ボタンを表示します。</summary>
	void ImGuiAudioControlsExtra() override;

	/// <summary>
	/// オブジェクトを初期化します。
	/// </summary>
	void InitializeObjects();
	/// <summary>
	/// カメラを初期化します。
	/// </summary>
	void InitializeCamera();

	/// <summary>
	/// アクティブなカメラを更新します。
	/// </summary>
	/// <returns></returns>
	TKM::Camera* UpdateActiveCamera();

	/// <summary>
	/// 敵データを読み込み、動作確認用の敵を生成します。
	/// </summary>
	void InitializeEnemies();

	/// <summary>
	/// プレイヤーの敗北とステージクリアを判定します。
	/// </summary>
	void CheckGameResult();

	/// <summary>落下・着地と、追従カメラに戻るまでの演出を更新します。</summary>
	void UpdateArrival(float deltaTime);

private:
	//======================================================================
	// 基本システム
	//======================================================================
	TKM::DirectXCommon* dxCommon_ = nullptr; // DirectX共通（デバイス/コマンド等）
	TKM::SrvManager* srvManager_ = nullptr; // SRV管理
	//======================================================================
	// スカイボックス
	//======================================================================
	TKM::Skybox skybox_; // GAMEの体内遠景
	struct PreparedResources {
		std::vector<std::pair<std::string, ModelData>> models;
		std::vector<std::pair<std::string, DirectX::ScratchImage>> textures;
		TKM::DirectXCommon::ShaderPair skyboxShaders;
		TKM::DirectXCommon::ShaderPair particleShaders;
		SoundData bgm{};
	};
	std::future<PreparedResources> preloadJob_;
	PreparedResources preparedResources_;
	std::size_t pipelineStep_ = 0;
	bool skyboxPrepared_ = false;
	//======================================================================
	// プレイヤー
	//======================================================================
	std::unique_ptr<Player> player_ = nullptr;

	std::unique_ptr<Stage> stage_ = nullptr; // 道路モデル

	//======================================================================
	// オブジェクト設定
	//======================================================================
	ObjectSettings objectSettings_; // オブジェクトの保存・編集設定
	CollisionSettings collisionSettings_; // オブジェクトの当たり判定設定
	GameUi gameUi_;
	MissionOverlay missionOverlay_;
	bool destinationSwarmStarted_ = false;
	struct Arrival {
		Vector3 spawnPosition{};
		Vector3 spawnRotation{};
		Vector3 spawnScale{};
		Vector3 cameraPosition{};
		Vector3 cameraRotation{};
		float cameraFov = 0.0f;
		float elapsed = 0.0f;
		bool active = true;
	} arrival_;
	bool showingMission_ = false;
	bool waitForStartKeyRelease_ = false;

	//======================================================================
	// 敵データ・敵管理
	//======================================================================
	std::unique_ptr<EnemyManager> enemyManager_ = nullptr;
};
