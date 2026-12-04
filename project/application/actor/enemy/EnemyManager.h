#pragma once

#include <cstddef>
#include <memory>
#include <vector>
#include <string>

#include "Vector3.h"

class Enemy;
class EnemyDataCatalog;

namespace TKM {
    class Camera;
    class DirectXCommon;
}

struct EnemyAttackEvent {

    // 攻撃を行った敵のID。
    std::string enemyId;

    // 攻撃が発生したときの敵の座標。
    Vector3 enemyPosition{ 0.0f, 0.0f, 0.0f };

    // ターゲットへ与えるダメージ量。
    float damage = 0.0f;
};

//=============================================================
// シーン内に存在するEnemyの所有と一括処理を担当するクラス。
// 生成要求、全個体の更新・描画、死亡個体の破棄、攻撃イベントの収集を行う。
// 1体ごとの移動方法や攻撃判断など、敵固有の行動は担当しない。
//=============================================================
class EnemyManager {
public:
    EnemyManager();
    ~EnemyManager();

    EnemyManager(const EnemyManager&) = delete;
    EnemyManager& operator=(const EnemyManager&) = delete;

    /// <summary>
    /// 敵の生成に必要な機能とデータカタログを登録する。
    /// </summary>
    void Initialize(TKM::DirectXCommon* dxCommon, TKM::Camera* camera, const EnemyDataCatalog& dataCatalog);

    /// <summary>
    /// 指定した敵IDのEnemyを生成する。
    /// </summary>
    /// <param name="enemyId">生成する敵の固有ID</param>
    /// <param name="position">敵を生成する座標</param>
    /// <param name="errorMessage">生成に失敗した理由</param>
    /// <returns>生成に成功した場合はtrue</returns>
    bool Spawn(const std::string& enemyId, const Vector3& position, std::string& errorMessage);

    /// <summary>
    /// 所有するすべての敵を更新する。
    /// </summary>
    void Update(float deltaTime, const Vector3& targetPosition);

    /// <summary>
    /// 生存中の敵をすべて描画する。
    /// </summary>
    void Draw();

    /// <summary>
    /// 管理中の敵をすべて破棄する。
    /// </summary>
    void Clear();

    //=============================================================
    // Getter
    //=============================================================

    /// <summary>
    /// 現在管理している敵の数を取得する。
    /// </summary>
    /// <returns>管理中の敵の数</returns>
    std::size_t GetEnemyCount() const { return enemies_.size(); }

    /// <summary>
    /// 現在管理している敵の一覧を取得する。
    /// </summary>
    /// <returns>管理中の敵の一覧</returns>
    const std::vector<std::unique_ptr<Enemy>>& GetEnemies() const { return enemies_; }

    /// <summary>
    /// このフレームに発生した敵の攻撃イベントを取得する。
    /// </summary>
    /// <returns>敵の攻撃イベント一覧</returns>
    const std::vector<EnemyAttackEvent>& GetAttackEvents() const { return attackEvents_; }

private:
    /// <summary>
    /// Enemyがこのフレームに発生させた攻撃情報を回収する。
    /// </summary>
    void CollectAttackEvent(const Enemy& enemy);

    /// <summary>
    /// HPが0になったEnemyを管理対象から削除する。
    /// </summary>
    void RemoveDeadEnemies();

    // これらはEnemyManagerが所有せず、シーン側が生存期間を管理する。
    TKM::DirectXCommon* dxCommon_ = nullptr;
    TKM::Camera* camera_ = nullptr;
    const EnemyDataCatalog* dataCatalog_ = nullptr;

    // unique_ptrにより、敵の破棄を自動化する。
    std::vector<std::unique_ptr<Enemy>> enemies_;

    // このフレームに発生した攻撃イベント。
    // Updateの開始時に毎フレーム空にする。
    std::vector<EnemyAttackEvent> attackEvents_;

};
