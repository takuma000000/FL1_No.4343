#include "UiEditorScene.h"

#if defined(_DEBUG) && defined(USE_IMGUI)
#include "DebugGameView.h"
#include "SceneManager.h"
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
	DrawToolbar();
	DrawInspector();
	layout_.Update();
}

void UiEditorScene::DrawSprite() {
	layout_.DrawBack();
	layout_.DrawFront();
}

void UiEditorScene::DrawToolbar() {
	DockWith("スプライト編集");
	if (ImGui::Begin("UIエディタ")) {
		ImGui::TextUnformatted("編集対象  GAME");
		if (ImGui::Button("ゲームに反映")) {
			layout_.SaveLayout();
		}
		ImGui::SameLine();
		if (ImGui::Button("ゲームで確認")) {
			if (layout_.SaveLayout()) {
				sceneManager_->ChangeScene("GAME");
			}
		}
		if (!layout_.GetMessage().empty()) {
			ImGui::TextWrapped("%s", layout_.GetMessage().c_str());
		}

		if (ImGui::BeginTabBar("UI項目")) {
			if (ImGui::BeginTabItem("素材")) {
				if (ImGui::GetTime() >= nextScan_) {
					textures_ = SpriteSettings::FindTextures();
					nextScan_ = ImGui::GetTime() + 1.0;
				}
				ImGui::SetNextItemWidth(-1.0f);
				ImGui::InputTextWithHint("##TextureSearch", "画像を検索", search_, sizeof(search_));
				if (ImGui::BeginChild("素材一覧")) {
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
				ImGui::EndTabItem();
			}
			ImGui::EndTabBar();
		}
	}
	ImGui::End();
}

void UiEditorScene::DrawInspector() {
	DockWith("情報");
	if (ImGui::Begin("UIプロパティ") && selection_) {
		ImGui::TextUnformatted(layout_.GetDisplayName(selection_).c_str());
		selection_->ImGuiDebug(true);
		if (layout_.IsPlacedSprite(selection_) && ImGui::Button("配置から削除")) {
			gizmo_.Clear();
			layout_.RemoveSprite(selection_);
			selection_ = nullptr;
		}
	}
	ImGui::End();
}

void UiEditorScene::EditCanvas() {
	if (TKM::DebugGameView::CanUseMouse() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
		const auto sprites = layout_.GetSpritesInDrawOrder();
		for (auto it = sprites.rbegin(); it != sprites.rend(); ++it) {
			if (gizmo_.IsMouseOver(*it)) {
				selection_ = *it;
				break;
			}
		}
	}
	gizmo_.Update(selection_);
}
#endif
