#pragma once
#include "ObjectEditor.h"
#include "ObjectSave.h"

#include "Player.h"

class EnemyManager;
class Stage;

//=============================================================
// ObjectSettingsクラス
// ゲームオブジェクトの保存・編集設定を管理するクラス。
// オブジェクト本体の所有権は持たない。
//=============================================================
class ObjectSettings {
public:
	/// <summary>
	/// オブジェクトの保存・編集設定を初期化します。
	/// </summary>
	/// <param name="player">Player</param>
	/// <param name="stage">ステージ</param>
	void Initialize(Player* player, Stage* stage);

	/// <summary>
	/// オブジェクトの保存・編集設定を終了します。
	/// </summary>
	void Finalize();

	/// <summary>
	/// 敵マネージャーを実行中の編集対象へ登録します。
	/// </summary>
	void RegisterEnemy(EnemyManager* enemyManager);

	/// <summary>
	/// ImGuiでオブジェクト編集画面を表示します。
	/// </summary>
	void ImGuiDebug();

private:
	//======================================================================
	// 保存・編集
	//======================================================================
	TKM::ObjectSave objectSave_;     // オブジェクト保存
	TKM::ObjectEditor objectEditor_; // オブジェクト編集
};