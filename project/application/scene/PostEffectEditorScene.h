#pragma once
#include "BaseScene.h"
#include "Object3d.h"
#include "PostEffectEditor.h"
#include <array>

//=============================================================
// PostEffectEditorSceneクラス
// 奥行きと動きのある画面でポストエフェクトを調整するシーン。
//=============================================================
class PostEffectEditorScene : public TKM::BaseScene {
public:
	explicit PostEffectEditorScene(TKM::DirectXCommon* dxCommon) : dxCommon_(dxCommon) {}
	bool ShowsCommonDebugWindows() const override { return false; }
	const char* GetSceneName() const override { return "POST_EFFECT_EDITOR"; }

	/// <summary>
	/// プレビュー用のカメラとモデルを初期化します。
	/// </summary>
	void Initialize() override;

	/// <summary>
	/// モデルを解放し、ゲーム側のエフェクト選択に戻します。
	/// </summary>
	void Finalize() override;

	/// <summary>
	/// モデルを動かし、調整した効果をプレビューに反映します。
	/// </summary>
	void Update() override;
	void Draw() override { Draw3D(); }
	void Draw3D() override;

private:
	TKM::DirectXCommon* dxCommon_;
	TKM::PostEffectEditor editor_;
	std::array<TKM::Object3d, 3> models_{};
	float time_ = 0.0f;
};
