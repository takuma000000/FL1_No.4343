#pragma once

#include "BaseScene.h"
#include "SpriteSettings.h"
#include "CameraManager.h"
#include "DirectionalLight.h"
#include "SkyBox.h"

#include <cstddef>
#include <memory>
#include <vector>

//=============================================================
// GameClearSceneクラス
// ゲームクリアシーンを管理するシーンクラス。
//=============================================================
class GameClearScene : public TKM::BaseScene {
public:
	GameClearScene(TKM::DirectXCommon* dxCommon, TKM::SrvManager* srvManager, std::size_t defeatedCount = 0)
		: dxCommon_(dxCommon),
		srvManager_(srvManager), defeatedCount_(defeatedCount) {}

	~GameClearScene() = default;

	const char* GetSceneName() const override {
		return "CLEAR";
	}

	/// <summary>
	/// シーンを初期化します。
	/// </summary>
	void Initialize() override;
	/// <summary>
	/// シーンを終了します。
	/// </summary>
	void Finalize() override;
	/// <summary>
	/// シーンを更新します。
	/// </summary>
	void Update() override;
	/// <summary>
	/// シーンを描画します。
	/// </summary>
	void Draw() override;
	/// <summary>
	/// 3Dオブジェクトを描画します。
	/// </summary>
	void Draw3D() override;
	/// <summary>
	/// スプライトを描画します。
	/// </summary>
	void DrawSprite() override;
	/// <summary>
	/// 背景を描画します。
	/// </summary>
	void DrawBack() override;
	/// <summary>
	/// ImGuiでデバッグ表示を行います。
	/// </summary>
	void ImGuiDebug();

	/// <summary>
	/// スプライトを初期化します。
	/// </summary>
	void InitializeSprite();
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
	TKM::Camera* UpdateActiveCamera();

private:
	/// <summary>撃破アイコンと桁スプライトを初期化します。</summary>
	void InitializeScore();
	/// <summary>遷移後に撃破数をカウントアップします。</summary>
	void UpdateScore(float deltaTime);
	/// <summary>現在の撃破数の桁を中央に並べます。</summary>
	void LayoutScore();

	SpriteSettings spriteSettings_;
	TKM::Skybox skybox_;
	//======================================================================
	// 基本システム
	//======================================================================
	TKM::DirectXCommon* dxCommon_ = nullptr;
	TKM::SrvManager* srvManager_ = nullptr;

	// ゲームから受け取った確定数と、カウントアップ中の表示数。
	std::size_t defeatedCount_ = 0;
	std::size_t displayedCount_ = 0;
	float scoreTime_ = 0.0f;
	TKM::Sprite defeatedVirus_;
	TKM::Sprite multiplicationSign_;
	std::vector<std::unique_ptr<TKM::Sprite>> scoreDigits_;
	std::size_t visibleDigits_ = 0;

	//======================================================================
	// ライト
	//======================================================================
	std::unique_ptr<TKM::DirectionalLight> directionalLight_ = nullptr;
};