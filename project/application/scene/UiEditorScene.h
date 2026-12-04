#pragma once

#include "BaseScene.h"
#include "SpriteGizmo.h"
#include "SpriteSettings.h"

#include <array>
#include <optional>
#include <iterator>

//=============================================================
// UiEditorSceneクラス
// 対象シーンのUI配置をプレビューし、編集・保存するシーン。
//=============================================================
class UiEditorScene : public TKM::BaseScene {
public:
	explicit UiEditorScene(TKM::DirectXCommon* dxCommon) : dxCommon_(dxCommon) {}
	bool ShowsCommonDebugWindows() const override { return false; }
	const char* GetSceneName() const override { return "UI_EDITOR"; }
	/// <summary>
	/// 最初の編集対象を読み込み、ゲームビューへの素材ドロップを有効にします。
	/// </summary>
	void Initialize() override;
	/// <summary>
	/// 素材ドロップを無効にし、各シーンの編集中の配置を解放します。
	/// </summary>
	void Finalize() override;
	/// <summary>
	/// 素材ドロップ、キャンバス操作、プロパティ編集を処理します。
	/// </summary>
	void Update() override;
	void Draw() override { DrawSprite(); }
	void Draw3D() override {}
	/// <summary>
	/// 対象シーンのUIを背景、前面の順にプレビューします。
	/// </summary>
	void DrawSprite() override;

private:
	/// <summary>
	/// 編集対象、素材一覧、配置済み一覧、プロパティを表示します。
	/// </summary>
	void DrawEditor();
	/// <summary>
	/// 選択中のスプライトの配置と見た目を編集します。
	/// </summary>
	void DrawInspector();
	/// <summary>
	/// クリックによる選択とギズモによる配置操作を処理します。
	/// </summary>
	void EditCanvas();

	TKM::DirectXCommon* dxCommon_;
	static constexpr const char* kTargets[] = { "GAME", "TITLE", "CLEAR", "GAMEOVER" };
	// 対象を切り替えても、エディタを開いている間は未反映の配置を保持する。
	std::array<std::optional<SpriteSettings>, std::size(kTargets)> layouts_;
	int targetIndex_ = 0;
	/// <summary>
	/// 選択を解除し、新しい対象の配置を初回だけ読み込みます。
	/// </summary>
	void SelectTarget(int index);
	SpriteSettings& Layout() { return *layouts_[targetIndex_]; }
	TKM::SpriteGizmo gizmo_;
	TKM::Sprite* selection_ = nullptr;
	std::vector<std::string> textures_;
	char search_[128]{};
	double nextScan_ = 0.0;
};
