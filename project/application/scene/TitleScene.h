#pragma once

#include "BaseScene.h"
#include "GameScene.h"
#include "SpriteSettings.h"
#include "CameraManager.h"
#include "Object3d.h"

#include <array>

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
	/// <summary>診察室と、変身・飛び込みに使うモデルを読み込みます。</summary>
	void InitializeObjects();
	/// <summary>進行時間に合わせて薬瓶、患者の口元、カメラを更新します。</summary>
	void UpdateIntroPose();

	SpriteSettings spriteSettings_;
	TKM::DirectXCommon* dxCommon_ = nullptr;
	TKM::SrvManager* srvManager_ = nullptr;

	std::unique_ptr<TKM::Object3d> room_;
	std::unique_ptr<TKM::Object3d> patient_;
	std::unique_ptr<TKM::Object3d> mouth_;
	std::unique_ptr<TKM::Object3d> mouthClosed_;
	std::unique_ptr<TKM::Object3d> vial_;
	std::unique_ptr<TKM::Object3d> character_;
	std::array<std::unique_ptr<TKM::Object3d>, 4> limbs_;
	std::unique_ptr<TKM::Sprite> transformGlow_;

	std::unique_ptr<GameScene> nextGame_;
	bool gamePrepared_ = false;
	bool startRequested_ = false;
	float introTime_ = 0.0f;
	bool showTransformGlow_ = false;
	bool introStarted_ = false;
	bool transitionRequested_ = false;
};
