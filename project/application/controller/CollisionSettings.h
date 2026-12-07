#pragma once
#include "CollisionCategory.h"
#include "Player.h"
#include <cstdint>
#include <map>
#include <string>

class EnemyManager;

//=============================================================
// CollisionSettingsクラス
// ゲーム内オブジェクトのコライダー登録を管理するクラス。
// オブジェクト本体の所有権は持たない。
//=============================================================
class CollisionSettings {
public:
	/// <summary>
	/// ゲーム内オブジェクトのコライダーを登録します。
	/// </summary>
	/// <param name="player">Player</param>
	void Initialize(Player* player);

	/// <summary>
	/// 生存中の敵を登録し、消滅した敵のコライダーを解除します。
	/// </summary>
	void SyncEnemies(const EnemyManager* enemyManager);

	/// <summary>
	/// プレイヤーが生存中の敵に接触しているか調べます。
	/// </summary>
	bool HasPlayerEnemyContact() const;

	/// <summary>
	/// 登録したコライダーを解除します。
	/// </summary>
	void Finalize();

private:
	// 個体IDと登録名を保持し、敵モデルの所有権はEnemyManagerに任せる。
	std::map<std::uint64_t, std::string> enemyColliderNames_;
};
