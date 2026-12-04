#pragma once

#include <filesystem>
#include <string>

#include "../EnemyData.h"

//=============================================================
// 敵JSONの解析と入力値の検証を担当するクラス。
// 読み込んだデータの保存・検索やEnemyの生成は担当しない。
//=============================================================
class EnemyDataLoader {
public:
    /// <summary>
    /// 指定されたJSONファイルから敵データを読み込む。
    /// </summary>
    /// <param name="filePath">読み込むJSONファイルのパス</param>
    /// <param name="outputData">読み込んだ敵データの格納先</param>
    /// <param name="errorMessage">失敗した場合のエラーメッセージ</param>
    /// <returns>読み込みに成功した場合はtrue</returns>
    static bool LoadFromFile(
        const std::filesystem::path& filePath,
        EnemyData& outputData,
        std::string& errorMessage
    );

private:
    /// <summary>
    /// 読み込んだ敵データが使用可能か検証する
    /// </summary>
    /// <param name="data">検証するデータ</param>
    /// <param name="errorMessage">検証に失敗した理由</param>
    /// <returns>すべての値が有効な場合はtrue</returns>
    static bool Validate(
        const EnemyData& data,
        std::string& errorMessage
    );

};
