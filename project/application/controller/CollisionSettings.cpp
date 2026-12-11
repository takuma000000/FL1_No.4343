#include "CollisionSettings.h"
#include "CollisionManager.h"
#include "Enemy.h"
#include "EnemyManager.h"

#include <set>

using namespace TKM;

void CollisionSettings::Initialize(Player* player) {
	auto* collisionManager = CollisionManager::GetInstance();

	//======================================================================
	// Player
	//======================================================================
	// モデルの中心とサイズは頂点情報から自動計算される。
	if (player) {
		collisionManager->RegisterAABB(
			"Player",
			player->GetObject3d(),
			CollisionCategory::Player
		);
	}
	collisionManager->AddCollisionPair(CollisionCategory::Player, CollisionCategory::Enemy);
}

void CollisionSettings::SyncEnemies(const EnemyManager* enemyManager) {
	auto* collisionManager = CollisionManager::GetInstance();
	std::set<std::uint64_t> aliveIds;

	if (enemyManager) {
		for (const auto& enemy : enemyManager->GetEnemies()) {
			if (!enemy || !enemy->IsAlive()) {
				continue;
			}

			const auto id = enemy->GetInstanceId();
			aliveIds.insert(id);
			if (enemyColliderNames_.contains(id)) {
				continue;
			}

			//======================================================================
			// Enemy
			//======================================================================
			// 敵ごとに、モデルの中心とサイズを使うAABBを登録する。
			const std::string name = "Enemy_" + std::to_string(id);
			if (collisionManager->RegisterAABB(
				name,
				enemy->GetObject3d(),
				CollisionCategory::Enemy
			)) {
				enemyColliderNames_.emplace(id, name);
			}
		}
	}

	// CollisionManagerの更新前に、消滅した敵への参照を取り除く。
	std::erase_if(enemyColliderNames_, [&](const auto& entry) {
		if (aliveIds.contains(entry.first)) {
			return false;
		}
		collisionManager->Unregister(entry.second);
		return true;
	});
}

bool CollisionSettings::HasPlayerEnemyContact() const {
	auto* collisionManager = CollisionManager::GetInstance();
	const auto* player = collisionManager->GetAABBCollider("Player");
	if (!player) {
		return false;
	}

	for (const auto& entry : enemyColliderNames_) {
		const auto* enemy = collisionManager->GetAABBCollider(entry.second);
		if (enemy && player->IsColliding(*enemy)) {
			return true;
		}
	}
	return false;
}

void CollisionSettings::Finalize() {
	SyncEnemies(nullptr);
	CollisionManager::GetInstance()->Unregister("Player");
}
