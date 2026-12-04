#pragma once

#include "BaseScene.h"
#include "SpriteGizmo.h"
#include "SpriteSettings.h"

#include <array>
#include <optional>
#include <iterator>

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
	static constexpr const char* kTargets[] = { "GAME", "TITLE", "CLEAR", "GAMEOVER" };
	std::array<std::optional<SpriteSettings>, std::size(kTargets)> layouts_;
	int targetIndex_ = 0;
	void SelectTarget(int index);
	SpriteSettings& Layout() { return *layouts_[targetIndex_]; }
	TKM::SpriteGizmo gizmo_;
	TKM::Sprite* selection_ = nullptr;
	std::vector<std::string> textures_;
	char search_[128]{};
	double nextScan_ = 0.0;
};
