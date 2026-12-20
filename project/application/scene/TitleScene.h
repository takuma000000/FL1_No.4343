#pragma once

#include "BaseScene.h"
#include "GameScene.h"
#include "SpriteSettings.h"
#include "TitleIntro.h"

#include <memory>

//=============================================================
// TitleSceneクラス
// タイトルシーンを管理するシーンクラス。
//=============================================================
class TitleScene : public TKM::BaseScene {
public:
	TitleScene(TKM::DirectXCommon* dxCommon, TKM::SrvManager* srvManager)
		: dxCommon_(dxCommon),
		srvManager_(srvManager) {}

	~TitleScene() = default;

	const char* GetSceneName() const override {
		return "TITLE";
	}

	/// <summary>
	/// タイトルシーンを初期化します。
	/// </summary>
	void Initialize() override;
	/// <summary>
	/// タイトルシーンを終了します。
	/// </summary>
	void Finalize() override;
	/// <summary>
	/// タイトルシーンを更新します。
	/// </summary>
	void Update() override;
	/// <summary>
	/// タイトルシーンを描画します。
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
private:
	SpriteSettings spriteSettings_;
	TKM::DirectXCommon* dxCommon_ = nullptr;
	TKM::SrvManager* srvManager_ = nullptr;

	TitleIntro intro_;

	std::unique_ptr<GameScene> nextGame_;
	bool gamePrepared_ = false;
	bool introStarted_ = false;
	bool transitionRequested_ = false;
};
