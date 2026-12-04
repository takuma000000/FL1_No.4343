#include "UiEditorScene.h"

#if defined(_DEBUG) && defined(USE_IMGUI)
#include "DebugGameView.h"
#include "imgui_internal.h"

namespace {
	// 初回だけ既存の編集用ドックに置く。
	void DockWith(const char* windowName) {
		if (const auto* window = ImGui::FindWindowByName(windowName); window && window->DockId != 0) {
			ImGui::SetNextWindowDockID(window->DockId, ImGuiCond_FirstUseEver);
		}
	}
}

void UiEditorScene::Initialize() {
	layout_.Initialize(dxCommon_);
	TKM::DebugGameView::acceptsUiTextures_ = true;
}

void UiEditorScene::Finalize() {
	TKM::DebugGameView::acceptsUiTextures_ = false;
	TKM::DebugGameView::droppedUiTexture_.clear();
	gizmo_.Clear();
	layout_.Finalize();
}

void UiEditorScene::Update() {
	auto& dropped = TKM::DebugGameView::droppedUiTexture_;
	if (!dropped.empty()) {
		if (auto* sprite = layout_.AddSprite(dropped, TKM::DebugGameView::droppedUiPosition_)) {
			gizmo_.Clear();
			selection_ = sprite;
		}
		dropped.clear();
	}

	EditCanvas();
	DrawEditor();
	for (const auto* sprite : layout_.GetSpritesInDrawOrder()) {
		const auto color = layout_.IsBackground(sprite)
			? IM_COL32(30, 85, 235, 255)
			: IM_COL32(255, 220, 45, 255);
		// 選択枠の下に太めに描き、両方の色が見えるようにする。
		gizmo_.DrawOutline(*sprite, color, sprite == selection_ ? 6.0f : 2.0f);
	}
	if (selection_) {
		gizmo_.Draw(*selection_);
	}
	layout_.Update();
}

void UiEditorScene::DrawSprite() {
	layout_.DrawBack();
	layout_.DrawFront();
}

void UiEditorScene::DrawEditor() {
	DockWith("オブジェクト編集");
	if (ImGui::Begin("UIエディタ")) {
		ImGui::TextUnformatted("編集対象  GAME");
		if (ImGui::Button("ゲームに反映")) {
			layout_.SaveLayout();
		}
		if (!layout_.GetMessage().empty()) {
			ImGui::TextWrapped("%s", layout_.GetMessage().c_str());
		}

		const ImVec2 listSize{ 0.0f, ImGui::GetTextLineHeightWithSpacing() * 7.0f };
		if (ImGui::BeginTabBar("UI項目")) {
			if (ImGui::BeginTabItem("素材")) {
				if (ImGui::GetTime() >= nextScan_) {
					textures_ = SpriteSettings::FindTextures();
					nextScan_ = ImGui::GetTime() + 1.0;
				}
				ImGui::SetNextItemWidth(-1.0f);
				ImGui::InputTextWithHint("##TextureSearch", "画像を検索", search_, sizeof(search_));
				if (ImGui::BeginChild("素材一覧", listSize)) {
					for (const auto& texture : textures_) {
						if (texture.find(search_) == std::string::npos) {
							continue;
						}
						ImGui::Selectable(texture.c_str());
						if (ImGui::BeginDragDropSource()) {
							ImGui::SetDragDropPayload(TKM::DebugGameView::kUiTexturePayload,
								texture.data(), texture.size());
							ImGui::TextUnformatted(texture.c_str());
							ImGui::EndDragDropSource();
						}
					}
				}
				ImGui::EndChild();
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem("配置済み")) {
				if (ImGui::BeginChild("配置済み一覧", listSize)) {
					const auto sprites = layout_.GetSpritesInDrawOrder();
					for (auto it = sprites.rbegin(); it != sprites.rend(); ++it) {
						auto* sprite = *it;
						ImGui::PushID(sprite);
						if (ImGui::Selectable(layout_.GetDisplayName(sprite).c_str(), selection_ == sprite)) {
							gizmo_.Clear();
							selection_ = sprite;
						}
						ImGui::PopID();
					}
				}
				ImGui::EndChild();
				ImGui::EndTabItem();
			}
			ImGui::EndTabBar();
		}
		ImGui::SeparatorText("プロパティ");
		DrawInspector();
	}
	ImGui::End();
}

void UiEditorScene::DrawInspector() {
	if (!selection_) {
		ImGui::TextDisabled("スプライトを選択");
		return;
	}
	ImGui::TextUnformatted(layout_.GetDisplayName(selection_).c_str());
	selection_->ImGuiTransform();
	bool background = layout_.IsBackground(selection_);
	if (ImGui::Checkbox("背景にする", &background)) {
		layout_.SetBackground(selection_, background);
	}
	ImGui::BeginDisabled(!layout_.CanRestorePlacement(selection_));
	if (ImGui::Button("元の配置に戻す")) {
		gizmo_.Clear();
		layout_.RestorePlacement(selection_);
	}
	ImGui::EndDisabled();
	if (ImGui::Button("配置から削除")) {
		gizmo_.Clear();
		layout_.RemoveSprite(selection_);
		selection_ = nullptr;
		return;
	}
	if (ImGui::CollapsingHeader("詳細")) {
		selection_->ImGuiAppearance();
	}
}

void UiEditorScene::EditCanvas() {
	if (TKM::DebugGameView::CanUseMouse() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)
		&& !gizmo_.IsMouseOverHandle(selection_)) {
		gizmo_.Clear();
		selection_ = nullptr;
		const auto sprites = layout_.GetSpritesInDrawOrder();
		for (auto it = sprites.rbegin(); it != sprites.rend(); ++it) {
			if (gizmo_.IsMouseOver(*it)) {
				selection_ = *it;
				layout_.BringToFront(selection_);
				break;
			}
		}
	}
	gizmo_.Update(selection_);
}
#endif
