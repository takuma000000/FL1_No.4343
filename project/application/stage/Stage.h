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
	/// <summary>
	/// 道路の幅内で、進行方向の奥端を越えたか調べます。
	/// </summary>
	bool HasPassedEnd(const Vector3& position) const;
	/// <summary>
	/// 山の壁に当たる移動を制限し、接線方向の移動は残す。
	/// </summary>
	Vector3 ResolvePlayerMovement(const Vector3& start, const Vector3& target, const Vector3& playerSize) const;

#ifdef _DEBUG
	void AddCollisionDebugLines() const;
#endif

#ifdef USE_IMGUI
	void ImGuiDebug();
#endif

private:
	void ResetRoadTransforms();

	std::vector<std::unique_ptr<TKM::Object3d>> roadObjects_;
};

