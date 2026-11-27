#include "EnemyManager.h"

#include <algorithm>
#include <cassert>
#include <utility>

#include "Enemy.h"
#include "EnemyFactory.h"
#include "data/EnemyDataCatalog.h"

#ifdef USE_IMGUI
#include "imgui.h"
#include "LineRenderer.h"
#endif

// Enemyの完全な型が見えているこのファイルで、
// コンストラクターとデストラクターを定義する。
EnemyManager::EnemyManager() = default;
EnemyManager::~EnemyManager() = default;

bool EnemyManager::Initialize(
    TKM::DirectXCommon* dxCommon,
    TKM::Camera* camera,
    const std::filesystem::path& dataDirectory,
    std::string& errorMessage
) {
    assert(dxCommon != nullptr && "EnemyManager::Initialize: dxCommon is null");
    assert(camera != nullptr && "EnemyManager::Initialize: camera is null");

    errorMessage.clear();
    if (!dxCommon || !camera) {
        errorMessage = "EnemyManagerの初期化に必要な機能が設定されていません。";
        return false;
    }

    auto dataCatalog = std::make_unique<EnemyDataCatalog>();
    if (!dataCatalog->LoadDirectory(dataDirectory, errorMessage)) {
        return false;
    }

    dxCommon_ = dxCommon;
    camera_ = camera;
    dataCatalog_ = std::move(dataCatalog);

    // 再初期化時に、以前の敵や未処理イベントを残さない。
    Clear();

    return true;
}

void EnemyManager::SetCamera(TKM::Camera* camera) {
    if (!camera) {
        return;
    }

    camera_ = camera;

    // カメラ切り替えを、すでに生成済みの敵にも反映する。
    for (const auto& enemy : enemies_) {
        enemy->SetCamera(camera_);
    }
}

bool EnemyManager::Spawn(
    const std::string& enemyId,
    const Vector3& position,
    std::string& errorMessage
) {
    // 前回のエラー内容が残らないように初期化する。
    errorMessage.clear();

    // Releaseビルドではassertが無効になるため、
    // 実際のポインタ確認も行う。
    if (!dxCommon_) {
        errorMessage =
            "EnemyManagerが初期化されていません: dxCommon is null";

        return false;
    }

    if (!camera_) {
        errorMessage =
            "EnemyManagerが初期化されていません: camera is null";

        return false;
    }

    if (!dataCatalog_) {
        errorMessage =
            "EnemyManagerが初期化されていません: dataCatalog is null";

        return false;
    }

    // IDは生成成功時だけ消費する。生成失敗時には同じIDを再利用する。
    std::unique_ptr<Enemy> enemy =
        EnemyFactory::Create(
            nextInstanceId_,
            enemyId,
            *dataCatalog_,
            position,
            dxCommon_,
            camera_,
            errorMessage
        );

    // 生成に失敗した場合は、エラー内容を呼び出し側へ返す。
    if (!enemy) {
        return false;
    }

    // 生成に成功したため、次の個体用IDへ進める。
    ++nextInstanceId_;

    // 生成に成功したEnemyを管理下に置く。
    enemies_.push_back(
        std::move(enemy)
    );

    return true;
}

void EnemyManager::Update(
    float deltaTime,
    const Vector3& targetPosition
) {

    // 前フレームの攻撃情報を残さないように初期化する。
    attackEvents_.clear();

#ifdef USE_IMGUI
    // デバッグ画面で停止中は、敵の移動・攻撃・死亡削除を行わない。
    if (debugPauseUpdate_) {
        return;
    }
#endif

    //=============================================================
    // 敵の更新と攻撃イベントの収集
    //=============================================================
    for (const auto& enemy : enemies_) {
        enemy->Update(deltaTime, targetPosition);

        // このフレームに攻撃していない敵は無視する。
        if (!enemy->DidAttackThisFrame()) {
            continue;
        }

        // Enemyへの参照を残すと、敵削除後に無効になる。
        // そのため、外部処理に必要な情報は値として保存する。
        EnemyAttackEvent attackEvent{};
        attackEvent.enemyInstanceId = enemy->GetInstanceId();
        attackEvent.enemyId = enemy->GetData().id;
        attackEvent.enemyPosition = enemy->GetPosition();
        attackEvent.damage = enemy->GetData().attackPower;

        attackEvents_.push_back(
            std::move(attackEvent)
        );
    }

    //=============================================================
    // 死亡した敵の破棄
    //=============================================================

    // HPが0になった敵を、全Enemyの更新後にまとめて破棄する。
    // イテレート中にeraseしないことで、参照の無効化を防ぐ。
    std::erase_if(
        enemies_,
        [](const std::unique_ptr<Enemy>& enemy) {
            return !enemy->IsAlive();
        }
    );
}

void EnemyManager::Draw() {
    if (!dxCommon_) {
        return;
    }

    for (const auto& enemy : enemies_) {
        enemy->Draw(dxCommon_);
    }
}

void EnemyManager::Clear() {
    // 管理中の敵と、未処理の攻撃イベントを破棄する。
    // nextInstanceId_は、過去の個体とのID重複を防ぐため維持する。
    enemies_.clear();
    attackEvents_.clear();
}

#ifdef USE_IMGUI
void EnemyManager::ImGuiDebug() {
    if (!ImGui::Begin("Enemy管理")) {
        ImGui::End();
        return;
    }

    ImGui::Text("管理中の敵: %zu", enemies_.size());
    ImGui::Checkbox("敵の更新を一時停止", &debugPauseUpdate_);
    ImGui::Checkbox(
        "Enemyの当たり判定を表示",
        &debugShowCollision_
    );

    ImGui::SeparatorText("敵の生成");

    ImGui::InputText(
        "敵ID",
        debugSpawnEnemyId_,
        sizeof(debugSpawnEnemyId_)
    );
    ImGui::DragFloat3(
        "生成座標",
        &debugSpawnPosition_.x,
        0.1f
    );

    if (ImGui::Button("敵を生成")) {
        std::string errorMessage;

        if (Spawn(
            debugSpawnEnemyId_,
            debugSpawnPosition_,
            errorMessage
        )) {
            debugMessage_ =
                "生成しました: " +
                std::string(debugSpawnEnemyId_);
            debugMessageIsError_ = false;
        } else {
            debugMessage_ = errorMessage;
            debugMessageIsError_ = true;
        }
    }

    ImGui::SameLine();

    if (ImGui::Button("すべて削除")) {
        Clear();
        debugMessage_ = "管理中の敵をすべて削除しました。";
        debugMessageIsError_ = false;
    }

    if (!debugMessage_.empty()) {
        if (debugMessageIsError_) {
            ImGui::TextColored(
                ImVec4(1.0f, 0.3f, 0.3f, 1.0f),
                "%s",
                debugMessage_.c_str()
            );
        } else {
            ImGui::TextColored(
                ImVec4(0.3f, 1.0f, 0.3f, 1.0f),
                "%s",
                debugMessage_.c_str()
            );
        }
    }

    ImGui::SeparatorText("敵の一覧");

    if (enemies_.empty()) {
        ImGui::TextDisabled("管理中の敵はいません。");
    }

    for (const auto& enemy : enemies_) {
        ImGui::PushID(
            static_cast<int>(enemy->GetInstanceId())
        );

        const EnemyData& data = enemy->GetData();
        const std::string label =
            data.displayName +
            "##Enemy" +
            std::to_string(enemy->GetInstanceId());

        if (ImGui::CollapsingHeader(label.c_str())) {
            ImGui::Text(
                "個体ID: %llu",
                static_cast<unsigned long long>(
                    enemy->GetInstanceId()
                )
            );
            ImGui::Text("種類ID: %s", data.id.c_str());
            ImGui::Text(
                "HP: %d / %d",
                enemy->GetCurrentHp(),
                data.maxHp
            );
            ImGui::Text(
                "索敵範囲: %.2f  攻撃範囲: %.2f",
                data.detectionRange,
                data.attackRange
            );

            Vector3 position = enemy->GetPosition();
            if (ImGui::DragFloat3(
                "座標",
                &position.x,
                0.1f
            )) {
                enemy->SetPosition(position);
            }

            ImGui::InputInt("適用ダメージ", &debugDamage_);
            debugDamage_ = (std::max)(1, debugDamage_);

            if (ImGui::Button("ダメージを適用")) {
                enemy->TakeDamage(debugDamage_);
            }
        }

        ImGui::PopID();
    }

    ImGui::End();
}

void EnemyManager::AddCollisionDebugLines() const {
    if (!debugShowCollision_) {
        return;
    }

    auto* lineRenderer =
        TKM::LineRenderer::GetInstance();

    // AABBと見分けやすいよう、Enemyの球形判定は黄色で表示する。
    constexpr TKM::LineRenderer::Color kCollisionColor{
        1.0f,
        1.0f,
        0.0f,
        1.0f
    };

    for (const auto& enemy : enemies_) {
        if (!enemy || !enemy->IsAlive()) {
            continue;
        }

        const float radius =
            enemy->GetCollisionRadius();

        lineRenderer->AddEllipsoid(
            enemy->GetPosition(),
            { radius, radius, radius },
            kCollisionColor
        );
    }
}
#endif
