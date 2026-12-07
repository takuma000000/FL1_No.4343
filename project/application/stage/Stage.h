#pragma once

#include "Object3d.h"

#include <memory>
#include <vector>

namespace TKM {
	class Camera;
}

class Stage
{
public:
	/// <summary>
	/// ステージの初期化
	/// </summary>
	/// <param name="dxCommon"></param>
	void Initialize(TKM::DirectXCommon* dxCommon);
	/// <summary>
	/// ステージの毎フレーム更新
	/// </summary>
	void Update();
	/// <summary>
	/// ステージの描画
	/// </summary>
	/// <param name="dxCommon"></param>
	void Draw(TKM::DirectXCommon* dxCommon);
	/// <summary>
	/// ステージにカメラ適用
	/// </summary>
	/// <param name="camera"></param>
	void SetCamera(TKM::Camera* camera);
	/// <summary>
	/// 保存対象となる直線道路を取得する。
	/// </summary>
	TKM::Object3d* GetRoadObject() const {
		return roadObjects_.empty() ? nullptr : roadObjects_.front().get();
	}
	/// <summary>
	/// 道路全体が奥のクリップ面に収まる描画距離を取得する。
	/// </summary>
	float GetRequiredFarClip(const TKM::Camera& camera) const;

#ifdef USE_IMGUI
	void ImGuiDebug();
#endif

private:
	void ResetRoadTransforms();

	std::vector<std::unique_ptr<TKM::Object3d>> roadObjects_;
};

