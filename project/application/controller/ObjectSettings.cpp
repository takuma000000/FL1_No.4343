#include "ObjectSettings.h"
#include "EnemyManager.h"
#include "../stage/Stage.h"

void ObjectSettings::Initialize(Player* player, Stage* stage) {
	// 保存先を設定
	objectSave_.SetSettingsPath("resources/data/GAME.json");

	// Playerを保存対象へ登録
	if (player) {
		objectSave_.RegisterObject(
			"Player",
			[player]() {
				TKM::ObjectSave::Values values{};

				values.position_ = player->GetPos();
				values.rotation_ = player->GetRotation();
				values.scale_ = player->GetScale();
				values.visible_ = player->IsVisible();

				return values;
			},
			[player](const TKM::ObjectSave::Values& values) {
				player->SetPos(values.position_);
				player->SetRotation(values.rotation_);
				player->SetScale(values.scale_);

				if (values.visible_.has_value()) {
					player->SetVisible(
						values.visible_.value()
					);
				}
			}
		);
	}

	// Stageを保存対象へ登録
	auto* road = stage ? stage->GetRoadObject() : nullptr;
	if (road) {
		objectSave_.RegisterObject(
			"Stage",
			[road, stage]() {
				return TKM::ObjectSave::Values{
					road->GetTranslate(),
					road->GetRotate(),
					road->GetScale(),
					std::nullopt,
					{ { "floor", stage->GetFloorColor() }, { "mountains", stage->GetMountainColor() } }
				};
			},
			[road, stage](const TKM::ObjectSave::Values& values) {
				road->SetTranslate(values.position_);
				road->SetRotate(values.rotation_);
				road->SetScale(values.scale_);
				const auto& colors = values.materialColors_;
				stage->SetFloorColor(colors.contains("floor") ? colors.at("floor") : Stage::kDefaultFloorColor);
				stage->SetMountainColor(colors.contains("mountains") ? colors.at("mountains") : Stage::kDefaultMountainColor);
			}
		);
	}

#ifdef USE_IMGUI

	// 編集画面へ保存機能を設定
	objectEditor_.SetObjectSave(&objectSave_);

	// Playerを編集対象へ登録
	if (player) {
		objectEditor_.RegisterObject(
			"Player",
			[player]() {
				player->ImGuiDebug();
			}
		);
	}

	// Stageを編集対象へ登録
	if (road) {
		objectEditor_.RegisterObject("Stage", [stage]() {
			stage->ImGuiDebug();
		});
	}

#endif

	// 全オブジェクトの登録後に保存値を読み込む
	objectSave_.LoadSettings();
}

void ObjectSettings::RegisterEnemy(EnemyManager* enemyManager) {
#ifdef USE_IMGUI
	if (enemyManager) {
		// 実行中の敵を操作するため、配置の保存・復元は表示しない。
		objectEditor_.RegisterObject("Enemy", [enemyManager]() {
			enemyManager->ImGuiDebug();
		}, false);
	}
#else
	(void)enemyManager;
#endif
}

void ObjectSettings::Finalize() {
	// オブジェクトへの参照を先に解除する
	objectEditor_.Clear();
	objectSave_.Clear();
}

void ObjectSettings::ImGuiDebug() {
#ifdef USE_IMGUI
	objectEditor_.ImGuiDebug();
#endif
}