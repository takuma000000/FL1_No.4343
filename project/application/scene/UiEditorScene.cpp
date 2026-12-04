#include "UiEditorScene.h"

#if defined(_DEBUG) && defined(USE_IMGUI)
#include "DebugGameView.h"
#include "imgui_internal.h"

namespace {
	const char* TextureLabel(const std::string& path) {
		const auto separator = path.find_last_of("/\\");
		return separator == std::string::npos ? path.c_str() : path.c_str() + separator + 1;
	}

	// 初回だけ既存の編集用ドックに置く。
	void DockWith(const char* windowName) {
		if (const auto* window = ImGui::FindWindowByName(windowName); window && window->DockId != 0) {
			ImGui::SetNextWindowDockID(window->DockId, ImGuiCond_FirstUseEver);
		}
	}
}

void UiEditorScene::Initialize() {
	SelectTarget(targetIndex_);
	TKM::DebugGameView::acceptsUiTextures_ = true;
}

void UiEditorScene::Finalize() {
	TKM::DebugGameView::acceptsUiTextures_ = false;
	TKM::DebugGameView::droppedUiTexture_.clear();
	gizmo_.Clear();
	for (auto& layout : layouts_) {
		if (layout) {
			layout->Finalize();
		}
	}
}

void UiEditorScene::SelectTarget(int index) {
	gizmo_.Clear();
	selection_ = nullptr;
	targetIndex_ = index;
	auto& layout = layouts_[index];
	if (!layout) {
		layout.emplace().Initialize(dxCommon_, kTargets[index]);
	}
}

void UiEditorScene::Update() {
	auto& dropped = TKM::DebugGameView::droppedUiTexture_;
	if (!dropped.empty()) {
		if (auto* sprite = Layout().AddSprite(dropped, TKM::DebugGameView::droppedUiPosition_)) {
			gizmo_.Clear();
			selection_ = sprite;
		}
		dropped.clear();
	}

	EditCanvas();
	DrawEditor();
	for (const auto* sprite : Layout().GetSpritesInDrawOrder()) {
		const auto color = Layout().IsBackground(sprite)
			? IM_COL32(30, 85, 235, 255)
			: IM_COL32(255, 220, 45, 255);
		// 選択枠の下に太めに描き、両方の色が見えるようにする。
		gizmo_.DrawOutline(*sprite, color, sprite == selection_ ? 6.0f : 2.0f);
	}
	if (selection_) {
		gizmo_.Draw(*selection_);
	}
	Layout().Update();
}

void UiEditorScene::DrawSprite() {
	Layout().DrawBack();
	Layout().DrawFront();
}

void UiEditorScene::DrawEditor() {
	DockWith("オブジェクト編集");
	if (ImGui::Begin("UIエディタ")) {
		int target = targetIndex_;
		if (ImGui::Combo("編集対象", &target, kTargets, IM_ARRAYSIZE(kTargets))) {
			SelectTarget(target);
		}
		if (ImGui::Button("反映")) {
			Layout().SaveLayout();
		}
		if (!Layout().GetMessage().empty()) {
			ImGui::TextWrapped("%s", Layout().GetMessage().c_str());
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
						ImGui::PushID(texture.c_str());
						ImGui::Selectable(TextureLabel(texture));
						if (ImGui::BeginDragDropSource()) {
							ImGui::SetDragDropPayload(TKM::DebugGameView::kUiTexturePayload,
								texture.data(), texture.size());
							ImGui::TextUnformatted(TextureLabel(texture));
							ImGui::EndDragDropSource();
						}
						ImGui::PopID();
					}
				}
				ImGui::EndChild();
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem("配置済み")) {
				if (ImGui::BeginChild("配置済み一覧", listSize)) {
					const auto sprites = Layout().GetSpritesInDrawOrder();
					for (auto it = sprites.rbegin(); it != sprites.rend(); ++it) {
						auto* sprite = *it;
						ImGui::PushID(sprite);
						if (ImGui::Selectable(TextureLabel(Layout().GetDisplayName(sprite)), selection_ == sprite)) {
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
	ImGui::TextUnformatted(TextureLabel(Layout().GetDisplayName(selection_)));
	selection_->ImGuiTransform();
	bool background = Layout().IsBackground(selection_);
	if (ImGui::Checkbox("背景にする", &background)) {
		Layout().SetBackground(selection_, background);
	}
	ImGui::BeginDisabled(!Layout().CanRestorePlacement(selection_));
	if (ImGui::Button("元の配置に戻す")) {
		gizmo_.Clear();
		Layout().RestorePlacement(selection_);
	}
	ImGui::EndDisabled();
	if (ImGui::Button("配置から削除")) {
		gizmo_.Clear();
		Layout().RemoveSprite(selection_);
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
		const auto sprites = Layout().GetSpritesInDrawOrder();
		for (auto it = sprites.rbegin(); it != sprites.rend(); ++it) {
			if (gizmo_.IsMouseOver(*it)) {
				selection_ = *it;
				Layout().BringToFront(selection_);
				break;
			}
		}
	}
	gizmo_.Update(selection_);
}
#endif
