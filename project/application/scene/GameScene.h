#pragma once
#include "BaseScene.h"

#include "Object3d.h"
#include "Sprite.h"
#include "ObjectSettings.h"
#include "CollisionSettings.h"
#include "GameUi.h"
#include "SkyBox.h"
#include "RadialBlurEffect.h"
#include "../stage/Stage.h"

#include <array>
#include <memory>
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

private:
	/// <summary>
	/// 最初のマップセットを読み込みます。
	/// </summary>
	bool InitializeRouteMaps();

	/// <summary>
	/// プレイヤー位置から左右ルートへの移動を判定します。
	/// </summary>
	void UpdateRouteSelection();

	/// <summary>
	/// 現在マップと左右ルートのCSVを地続きに読み込みます。
	/// </summary>
	bool LoadRouteMapSet(const std::string& currentMapCsv, const Vector3& currentMapWorldOffset);

	/// <summary>
	/// 選択したルートへ進みます。
	/// </summary>
	void AdvanceRouteMap(bool leftRoute);

	/// <summary>
	/// マップCSVに記載されたObject3dを生成します。
	/// </summary>
	bool LoadRouteMapObjects(
		const std::string& mapCsv,
		const Vector3& basePosition,
		std::vector<std::unique_ptr<TKM::Object3d>>& objects
	);

	//======================================================================
	// 基本システム
	//======================================================================
	TKM::DirectXCommon* dxCommon_ = nullptr; // DirectX共通（デバイス/コマンド等）
	TKM::SrvManager* srvManager_ = nullptr; // SRV管理
	//======================================================================
	// スカイボックス
	//======================================================================
	TKM::Skybox skybox_; // GAMEの体内遠景
	//======================================================================
	// プレイヤー
	//======================================================================
	std::unique_ptr<Player> player_ = nullptr;

	std::unique_ptr<Stage> stage_ = nullptr; // 道路モデル

	//======================================================================
// ルートマップ
//======================================================================
	std::vector<std::unique_ptr<TKM::Object3d>> routeMapObjects_;
	std::string currentRouteMapCsv_;
	std::string leftRouteMapCsv_;
	std::string rightRouteMapCsv_;
	Vector3 currentMapWorldOffset_{ 0.0f, 0.0f, 0.0f };
	Vector3 leftRouteMapOffset_{ 0.0f, 0.0f, 0.0f };
	Vector3 rightRouteMapOffset_{ 0.0f, 0.0f, 0.0f };
	bool routeAdvanced_ = false;

	//======================================================================
	// オブジェクト設定
	//======================================================================
	ObjectSettings objectSettings_; // オブジェクトの保存・編集設定
	CollisionSettings collisionSettings_; // オブジェクトの当たり判定設定
	GameUi gameUi_;
	TKM::RadialBlurEffect hitBlur_;
	bool defeatBlur_ = false; // 撃破ブラーが終わるまで通常ヒットによる上書きを防ぐ
	TKM::Sprite missionPanel_;
	void UpdateMissionAnimation(float deltaTime);

	TKM::Sprite missionRoute_;
	TKM::Sprite missionPlayer_;
	TKM::Sprite missionShot_;
	std::array<TKM::Sprite, 5> missionViruses_;
	float missionTime_ = 0.0f;
	bool showingMission_ = true;
	bool waitForStartKeyRelease_ = false;

	//======================================================================
	// 敵データ・敵管理
	//======================================================================
	std::unique_ptr<EnemyManager> enemyManager_ = nullptr;
};
