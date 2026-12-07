#include "CollisionSettings.h"
#include "CollisionCategory.h"
#include "CollisionManager.h"
#include "Enemy.h"

using namespace TKM;

void CollisionSettings::Initialize(
	Player* player,
	const Enemy* enemy
) {
	// 1. ゲーム内で使用するコライダーを登録する
	RegisterColliders(
		player,
		enemy
	);

	// 2. 当たり判定を行う組み合わせを登録する
	RegisterCollisionPairs();
}

void CollisionSettings::RegisterColliders(
	Player* player,
	const Enemy* enemy
) {
	// 登録に必要なオブジェクトが未生成の場合は処理しない
	if (!player) {
		return;
	}

	auto* collisionManager =
		CollisionManager::GetInstance();

	//======================================================================
	// Player
	//======================================================================
	// PlayerのObject3dと種類を登録する。
	// モデルの中心とサイズは頂点情報から自動計算される。
	collisionManager->RegisterAABB(
		"Player",
		player->GetObject3d(),
		CollisionCategory::Player
	);

	//======================================================================
	// Enemy
	//======================================================================
	// EnemyのObject3dと種類を登録する。
	// モデルの中心とサイズは頂点情報から自動計算される。
	if (enemy) {
		collisionManager->RegisterAABB(
			"Enemy",
			enemy->GetObject3d(),
			CollisionCategory::Enemy
		);
	}
}

void CollisionSettings::RegisterCollisionPairs() {
	// CollisionCategory::を省略して書けるようにする
	using enum TKM::CollisionCategory;

	//======================================================================
	// 当たり判定を行う組み合わせ
	//======================================================================
	RegisterPair(Player, Enemy); // PlayerとEnemy
}

void CollisionSettings::RegisterPair(
	TKM::CollisionCategory first,
	TKM::CollisionCategory second
) {
	CollisionManager::GetInstance()->AddCollisionPair(
		first,
		second
	);
}

void CollisionSettings::UnregisterEnemy() {
	CollisionManager::GetInstance()->Unregister(
		"Enemy"
	);
}

void CollisionSettings::Finalize() {
	UnregisterEnemy();

	// Playerのコライダー登録を解除する
	CollisionManager::GetInstance()->Unregister(
		"Player"
	);
}
