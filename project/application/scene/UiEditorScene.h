#pragma once

#include "BaseScene.h"
#include "SpriteGizmo.h"
#include "SpriteSettings.h"

class UiEditorScene : public TKM::BaseScene {
public:
	explicit UiEditorScene(TKM::DirectXCommon* dxCommon) : dxCommon_(dxCommon) {}
	bool ShowsCommonDebugWindows() const override { return false; }
	const char* GetSceneName() const override { return "UI_EDITOR"; }
	void Initialize() override;
	void Finalize() override;
	void Update() override;
	void Draw() override { DrawSprite(); }
	void Draw3D() override {}
	void DrawSprite() override;

private:
	void DrawEditor();
	void DrawInspector();
	void EditCanvas();

	TKM::DirectXCommon* dxCommon_;
	SpriteSettings layout_;
	TKM::SpriteGizmo gizmo_;
	TKM::Sprite* selection_ = nullptr;
	std::vector<std::string> textures_;
	char search_[128]{};
	double nextScan_ = 0.0;
};
