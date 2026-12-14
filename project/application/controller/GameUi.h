#pragma once

#include "SpriteSettings.h"
#include <array>
#include <memory>

class Player;
class EnemyManager;

namespace TKM {
    class Camera;
}

//=============================================================
// GameUiクラス
// ゲームシーンのUIを管理し、入力などに応じて表示を更新する。
//=============================================================
class GameUi {
public:
    /// <summary>
    /// GAMEの配置を読み込み、キー表示に使うスプライトを登録します。
    /// </summary>
    void Initialize(TKM::DirectXCommon* dxCommon);
    /// <summary>
    /// 入力状態を表示に反映してから、配置済みスプライトを更新します。
    /// </summary>
    void Update(float deltaTime);
    /// <summary>体温計の表示と警告演出を調整します。</summary>
    void ImGuiThermometer();
    /// <summary>
    /// 被弾した敵のモデル範囲を画面に投影し、頭上のHPゲージを更新します。
    /// </summary>
    void UpdateEnemyHpGauges(const EnemyManager* enemies, const TKM::Camera* camera);
    /// <summary>
    /// 3Dシーンの描画前に背景UIを描画します。
    /// </summary>
    void DrawBack();
    /// <summary>
    /// 3Dシーンの描画後に前面UIを描画します。
    /// </summary>
    void DrawFront();
    /// <summary>
    /// キー表示の参照を解除し、読み込んだUIを解放します。
    /// </summary>
    void Finalize();

    /// <summary>
    /// HP・体温ゲージの参照元プレイヤーを設定します。
    /// </summary>
    void SetPlayer(const Player* player);

private:
    // layout_ が所有するスプライトと、入力キー・通常色の組。
    struct KeyIndicator {
        TKM::Sprite* sprite;
        unsigned char key;
        Vector4 normalColor;
    };

    /// <summary>
    /// 押下中は対応する画像を青くし、離したら配置データの色に戻します。
    /// </summary>
    void UpdateKeyIndicators();

    /// <summary>
    /// プレイヤーのHPに合わせてHPバーの長さと色を更新します。
    /// </summary>
    void UpdateHpGauge();

    /// <summary>
    /// プレイヤーの体温に合わせて液柱、目盛り上の指標、数値を更新します。
    /// </summary>
    void UpdateTempGauge(float deltaTime = 0.0f);
    void InitializeThermometer();

    // UIエディタで保存した配置と、描画するスプライト本体。
    SpriteSettings layout_;
    std::vector<KeyIndicator> keyIndicators_;

    // 同じフレームに描く敵ごとにスプライトを確保し、次のフレームで再利用する。
    struct EnemyHpGauge {
        TKM::Sprite border;
        TKM::Sprite background;
        TKM::Sprite fill;
    };
    std::vector<std::unique_ptr<EnemyHpGauge>> enemyHpGauges_;
    std::size_t visibleEnemyHpGaugeCount_ = 0;
    TKM::DirectXCommon* dxCommon_ = nullptr;

    const Player* player_ = nullptr;

    // HPバー用（上側）
    std::unique_ptr<TKM::Sprite> hpGaugeBg_;     // HPゲージ背景
    std::unique_ptr<TKM::Sprite> hpGaugeBar_;    // HPゲージ中身（伸び縮みするバー）
    Vector2 hpGaugePos_ = { 40.0f, 40.0f };      // 上段に配置
    Vector2 hpGaugeSize_ = { 240.0f, 22.0f };

    // 体温ゲージ用（下側）
    struct ThermometerAppearance {
        Vector2 position{ 40.0f, 68.0f };
        float scale = 1.0f;
        float panelOpacity = 1.0f;
        float pulsePeriod = 0.50f;
        float pulseSpread = 44.0f;
        float pulseIntensity = 1.0f;
        Vector3 warningColor{ 1.0f, 0.0f, 0.0f };
    };
    ThermometerAppearance thermometerAppearance_;
    bool previewThermometerWarning_ = false;
    std::unique_ptr<TKM::Sprite> thermometerPulse_;
    std::unique_ptr<TKM::Sprite> thermometerWarning_; // 高温時に脈打つ枠の光
    float thermometerWarningTime_ = 0.0f;
    bool showThermometerWarning_ = false;
    std::unique_ptr<TKM::Sprite> thermometerFace_; // 目盛り付きの文字盤
    std::unique_ptr<TKM::Sprite> thermometerFill_; // 体温に応じて伸びる液柱
    std::unique_ptr<TKM::Sprite> thermometerMarker_;
    std::array<std::unique_ptr<TKM::Sprite>, 3> thermometerDigits_; // 整数2桁と小数1桁
};