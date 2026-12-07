#pragma once
#include "BaseScene.h"

//=============================================================
// InstructionsSceneクラス
// ゲームの操作説明を表示するためのシーン。
//=============================================================
class InstructionsScene : public TKM::BaseScene {
public:
	const char* GetSceneName() const override { return "INSTRUCTIONS"; }
	void Initialize() override {}
	void Finalize() override {}
	void Update() override {}
	void Draw() override {}
};
