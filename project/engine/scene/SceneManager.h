#pragma once
#include "BaseScene.h"
#include "DirectXCommon.h"
#include "AbstractSceneFactory.h"
#include "SceneTransition.h"
#include <memory>
#include <string>

//=============================================================
// SceneManagerクラス
// シーンの管理を行うクラス
//=============================================================
namespace TKM {
	class SceneManager {
	public:
		//=============================================================
		// 生成・破棄
		//=============================================================

		/// <summary>
		/// SceneManagerを破棄します。
		/// </summary>
		~SceneManager();

		/// <summary>
		/// シーン管理とシーン遷移表示を初期化します。
		/// </summary>
		void Initialize(TKM::DirectXCommon* dxCommon);

		//=============================================================
		// 更新・描画
		//=============================================================

		/// <summary>
		/// SceneManagerを更新します。
		/// </summary>
		void Update();

		/// <summary>
		/// SceneManagerを描画します。
		/// </summary>
		void Draw();

		/// <summary>
		/// 3Dオブジェクトを描画します。
		/// </summary>
		void Draw3D();

		/// <summary>
		/// Spriteを描画します。
		/// </summary>
		void DrawSprite();

		/// <summary>
		/// シーン切り替えのフェードを描画します。
		/// </summary>
		void DrawTransition();
		bool ShowsCommonDebugWindows() const { return !scene_ || scene_->ShowsCommonDebugWindows(); }

		//=============================================================
		// シーン制御
		//=============================================================

		/// <summary>
		/// アプリ終了を要求します。
		/// </summary>
		void RequestQuit() { quitRequested_ = true; }

		/// <summary>
		/// 終了要求中かを取得します。
		/// </summary>
		/// <returns>終了要求中ならtrue</returns>
		bool IsQuitRequested() const { return quitRequested_; }
		bool IsTransitioning() const { return sceneTransition_.IsActive(); }

		/// <summary>
		/// シーン名を指定して次のシーンへ切り替えます。
		/// </summary>
		/// <param name="sceneName">切り替え先のシーン名</param>
		void ChangeScene(const std::string& sceneName);

		/// <summary>
		/// 今回の切り替えに使う演出を指定します。
		/// </summary>
		void ChangeScene(const std::string& sceneName, SceneTransition::Type transitionType);

		/// <summary>コンストラクター引数を持つシーンへ切り替えます。</summary>
		void ChangeScene(std::unique_ptr<BaseScene> nextScene, SceneTransition::Type transitionType);

		void SetTransitionType(SceneTransition::Type type) { defaultTransitionType_ = type; }
		SceneTransition::Type GetTransitionType() const { return defaultTransitionType_; }

		/// <summary>
		/// シーン切り替えフェードの片道時間を秒単位で設定します。
		/// </summary>
		void SetFadeDuration(float duration) {
			sceneTransition_.SetDuration(duration);
		}

		//=============================================================
		// Setter
		//=============================================================

		/// <summary>
		/// シーンファクトリーを設定します。
		/// </summary>
		/// <param name="sceneFactory">シーンファクトリー</param>
		void SetSceneFactory(TKM::AbstractSceneFactory* sceneFactory) {
			sceneFactory_ = sceneFactory;
		}

		/// <summary>
		/// 次のシーンを設定します。
		/// </summary>
		/// <param name="nextScene">次に切り替えるシーン</param>
		void SetNextScene(std::unique_ptr<TKM::BaseScene> nextScene) {
			nextScene_ = std::move(nextScene);
		}

	private:
		//=============================================================
		// シーン
		//=============================================================

		std::unique_ptr<TKM::BaseScene> scene_ = nullptr;     // 現在のシーン
		std::unique_ptr<TKM::BaseScene> nextScene_ = nullptr; // 次のシーン

		//=============================================================
		// 共通参照
		//=============================================================

		TKM::DirectXCommon* dxCommon_ = nullptr;          // DirectX共通管理
		TKM::AbstractSceneFactory* sceneFactory_ = nullptr; // シーンファクトリー

		//=============================================================
		// 状態
		//=============================================================

		bool quitRequested_ = false; // アプリ終了要求フラグ

		//=============================================================
		// シーン遷移
		//=============================================================

		SceneTransition sceneTransition_;
		SceneTransition::Type defaultTransitionType_ = SceneTransition::Type::DiagonalWipe;

		/// <summary>
		/// 保留中のシーンへ実際に切り替えます。
		/// </summary>
		void SwitchScene();
	};
}
