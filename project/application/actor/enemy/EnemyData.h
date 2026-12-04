#pragma once

#include <string>

#include "EnemyAttribute.h"
#include "EnemyType.h"

#include "Vector3.h"

//=============================================================
// JSONから読み込んだ、敵1種類分の変更されない設定値を保持する。
// 現在HP、現在座標、クールタイムなど実行中に変化する状態は保持しない。
//=============================================================
struct EnemyData {
    //=========================================================
    // 基本パラメータ
    //=========================================================
    std::string modelName;              // モデル名
    int maxHp = 1;                      // 最大HP
    float moveSpeed = 1.0f;             // 1秒間に移動する距離
    float attackPower = 1.0f;           // 攻撃力
    float attackRange = 2.0f;           // 攻撃を開始する距離
    float collisionRadius = 1.0f;       // 球形の当たり判定に使う半径
    Vector3 scale{ 1.0f, 1.0f, 1.0f };  // モデルの大きさ

    //=========================================================
    // 外部データ用の追加パラメータ
    //=========================================================
    std::string id;                     // 敵を識別する固有ID
    std::string displayName;            // 画面表示用の名称
    EnemyType type = EnemyType::Normal; // 敵の行動形式
    float detectionRange = 0.0f;        // プレイヤーを発見する距離
    float attackInterval = 1.0f;        // 攻撃後の待ち時間（秒）
    int antibodyPoint = 0;              // 撃破時に獲得する抗体ポイント

    //=========================================================
    // 見た目の待機モーション
    //=========================================================
    float bobAmplitude = 0.0f;          // 上下に動く幅
    float bobFrequency = 0.0f;          // 1秒あたりの上下運動回数
    float rotationSpeed = 0.0f;         // Y軸回転速度（ラジアン/秒）

    //=========================================================
    // 属性
    //=========================================================
    EnemyAttribute attribute = EnemyAttribute::Natural; // 敵の属性
    EnemyAttribute weakness = EnemyAttribute::None;     // 弱点属性
    EnemyAttribute resistance = EnemyAttribute::None;   // 耐性属性
};
