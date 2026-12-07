#include "SceneFactory.h"
#include "TitleScene.h"
#include "GameScene.h"
#include "GameClearScene.h"
#include "GameOverScene.h"
#include "InstructionsScene.h"
#include "ParticleEditorScene.h"
#if defined(_DEBUG) && defined(USE_IMGUI)
#include "UiEditorScene.h"
#include "PostEffectEditorScene.h"
#endif

namespace TKM {
	std::unique_ptr<TKM::BaseScene> SceneFactory::CreateScene(const std::string& sceneName) {
#if defined(_DEBUG) && defined(USE_IMGUI)
		if (sceneName == "POST_EFFECT_EDITOR") {
			return std::make_unique<PostEffectEditorScene>(dxCommon_);
		}
		if (sceneName == "UI_EDITOR") {
			return std::make_unique<UiEditorScene>(dxCommon_);
		}
#endif
		// シーン名に応じてシーンを生成して返す
		if (sceneName == "PARTICLE_EDITOR") {
			return std::make_unique<ParticleEditorScene>(dxCommon_, srvManager_);
		} else if (sceneName == "TITLE") {
			return std::make_unique<TitleScene>(dxCommon_, srvManager_);
		} else if (sceneName == "GAME") { // "GAME"というシーン名でゲーム本編シーンを生成
			return std::make_unique<GameScene>(dxCommon_, srvManager_);
		} else if (sceneName == "CLEAR") { // "CLEAR"というシーン名でゲームクリアシーンを生成
			return std::make_unique<GameClearScene>(dxCommon_, srvManager_);
		} else if (sceneName == "INSTRUCTIONS") {
			return std::make_unique<InstructionsScene>(dxCommon_);
		} else if (sceneName == "GAMEOVER") { // "GAMEOVER"というシーン名でゲームオーバーシーンを生成
			return std::make_unique<GameOverScene>(dxCommon_, srvManager_);
		}
		// シーン名が不明な場合はnullptrを返す
		return nullptr;
	}
}