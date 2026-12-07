#pragma once
#include "BaseScene.h"
#include "Sprite.h"
#include "SpriteGizmo.h"

//=============================================================
// InstructionsSceneクラス
// ゲームの操作説明を表示するためのシーン。
//=============================================================
class InstructionsScene : public TKM::BaseScene {
public:
	explicit InstructionsScene(TKM::DirectXCommon* dxCommon);
	const char* GetSceneName() const override { return "INSTRUCTIONS"; }
	void Initialize() override;
	void Finalize() override {}
	void Update() override;
	void Draw() override { DrawSprite(); }
	void Draw3D() override {}
	void DrawSprite() override;

private:
	/// <summary>説明パネル全体の位置と拡大率を調整します。</summary>
	void ImGuiLayout();

	void UpdateSprites(bool allowMouseEditing);
	void EditPanelWithMouse(float fit, Vector2 screenCenter);
	Vector2 GetPanelMargins() const;
	float GetMaxPanelScale() const;

	TKM::DirectXCommon* dxCommon_;
	TKM::Sprite panel_;
	TKM::Sprite player_;
	TKM::Sprite virus_;
	TKM::Sprite shot_;
	TKM::Sprite impact_;
	Vector2 panelOffset_{};
	float panelScale_ = 1.0f;
	float panelRotation_ = 0.0f;
	TKM::SpriteGizmo panelGizmo_;
	bool panelSelected_ = false;
	float time_ = 0.0f;
};
