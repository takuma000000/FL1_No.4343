#pragma once
#include "BaseScene.h"
#include "Sprite.h"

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
	void UpdateSprites();

	TKM::DirectXCommon* dxCommon_;
	TKM::Sprite panel_;
	TKM::Sprite player_;
	TKM::Sprite virus_;
	TKM::Sprite shot_;
	TKM::Sprite impact_;
	float time_ = 0.0f;
};
