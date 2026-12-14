#pragma once

#include <cstdint>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "Vector3.h"

class Enemy;
class EnemyDataCatalog;

namespace TKM {
    class Camera;
    class DirectXCommon;
}

struct EnemyAttackEvent {
    // 同じ種類の敵が複数いても区別できる、生成個体ごとのID。
    std::uint64_t enemyInstanceId = 0;

    // JSONに定義された敵の種類ID（例: BasicVirus）。
    std::string enemyId;

    // 攻撃が発生したときの敵の座標。
    Vector3 enemyPosition{ 0.0f, 0.0f, 0.0f };

    // ターゲットへ与えるダメージ量。
    float damage = 0.0f;
};

//=============================================================
// シーン内に存在するEnemyの所有と一括処理を担当するクラス。
// 敵データの準備、生成要求、全個体の更新・描画、死亡個体の破棄を行う。
// 1体ごとの移動方法や攻撃判断など、敵固有の行動は担当しない。
//=============================================================
class EnemyManager {
public:
    EnemyManager();
    ~EnemyManager();

    EnemyManager(const EnemyManager&) = delete;
    EnemyManager& operator=(const EnemyManager&) = delete;

    /// <summary>
    /// 敵の生成に必要な機能を登録し、敵データを読み込む。
    /// </summary>
    bool Initialize(
        TKM::DirectXCommon* dxCommon,
        TKM::Camera* camera,
        const std::filesystem::path& dataDirectory,
        std::string& errorMessage
    );

    /// <summary>
    /// 管理中の敵へ描画用カメラを設定する。
    /// </summary>
    void SetCamera(TKM::Camera* camera);

    /// <summary>敵を生成せずにモデルと付属テクスチャを読み込む。</summary>
    void PreloadModel(const std::string& enemyId) const;

    /// <summary>
    /// 指定した敵IDのEnemyを生成する。
    /// </summary>
    /// <param name="enemyId">生成する敵の固有ID</param>
    /// <param name="position">敵を生成する座標</param>
    /// <param name="errorMessage">生成に失敗した理由</param>
    /// <returns>生成に成功した場合はtrue</returns>
    bool Spawn(
        const std::string& enemyId,
        const Vector3& position,
        std::string& errorMessage
    );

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

#ifdef USE_IMGUI
    /// <summary>
    /// 呼び出し元のImGuiウィンドウ内に実行中の敵を確認・操作する項目を表示する。
    /// </summary>
    void ImGuiDebug();

    /// <summary>
    /// Enemyの当たり判定範囲をデバッグラインへ追加する。
    /// </summary>
    void AddCollisionDebugLines() const;
#endif

    //=============================================================
    // Getter
    //=============================================================

    /// <summary>
    /// 現在管理している敵の数を取得する。
    /// </summary>
    /// <returns>管理中の敵の数</returns>
    std::size_t GetEnemyCount() const { return enemies_.size(); }

    /// <summary>今回のプレイでHPが0になった敵の数を取得する。</summary>
    std::size_t GetDefeatedCount() const;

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

    // DirectXCommonとCameraは所有せず、シーン側が生存期間を管理する。
    TKM::DirectXCommon* dxCommon_ = nullptr;
    TKM::Camera* camera_ = nullptr;

    // EnemyManagerが敵データの読み込み結果を所有する。
    std::unique_ptr<EnemyDataCatalog> dataCatalog_;

    // unique_ptrにより、敵の破棄を自動化する。
    std::vector<std::unique_ptr<Enemy>> enemies_;
    std::size_t removedDefeatedCount_ = 0;

    // このフレームに発生した攻撃イベント。
    // Updateの開始時に毎フレーム空にする。
    std::vector<EnemyAttackEvent> attackEvents_;

    // 次に生成する敵へ割り当てるID。
    // Clear後も過去の個体と重複しないよう、Clearではリセットしない。
    std::uint64_t nextInstanceId_ = 1;

#ifdef USE_IMGUI
    // デバッグ画面から生成する敵の設定。
    char debugSpawnEnemyId_[64] = "BasicVirus";
    Vector3 debugSpawnPosition_{ 0.0f, 0.0f, 0.0f };
    int debugDamage_ = 1;
    bool debugPauseUpdate_ = false;
    bool debugShowCollision_ = true;

    // 生成処理の結果をデバッグ画面へ表示する。
    std::string debugMessage_;
    bool debugMessageIsError_ = false;
#endif
};
