#pragma once
#include "BaseScene.h"
#include "ParticleEditor.h"

//=============================================================
// ParticleEditorSceneクラス
// パーティクルを編集するためのプレビュー環境を管理するシーン。
//=============================================================
class ParticleEditorScene : public TKM::BaseScene {
public:
	ParticleEditorScene(TKM::DirectXCommon* dxCommon, TKM::SrvManager* srvManager)
		: dxCommon_(dxCommon), srvManager_(srvManager) {}
	bool ShowsCommonDebugWindows() const override { return false; }
	const char* GetSceneName() const override { return "PARTICLE_EDITOR"; }
	/// <summary>
	/// プレビュー用カメラ、パーティクル管理、編集画面を初期化します。
	/// </summary>
	void Initialize() override;
	/// <summary>
	/// プレビューの再生を止め、パーティクルグループを解放します。
	/// </summary>
	void Finalize() override;
	/// <summary>
	/// 編集画面とカメラを更新し、一時停止の状態をプレビューに反映します。
	/// </summary>
	void Update() override;
	void Draw() override { Draw3D(); }
	/// <summary>
	/// プレビュー中のパーティクルと、デバッグ時の床グリッドを描画します。
	/// </summary>
	void Draw3D() override;
	void DrawBack() override {}
	void DrawSprite() override {}
private:
	TKM::DirectXCommon* dxCommon_;
	TKM::SrvManager* srvManager_;
	TKM::ParticleEditor editor_;
	bool showGrid_ = true;
};
