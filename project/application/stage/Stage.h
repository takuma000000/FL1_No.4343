#pragma once

#include "Object3d.h"
#include "StageRoute.h"

#include <memory>
#include <optional>
#include <array>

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
	/// <summary>指定した番号の道路モデルのパスを返します。範囲外はnullptrです。</summary>
	static const char* GetModelPath(std::size_t index);
	/// <summary>
	/// ステージの毎フレーム更新
	/// </summary>
	void Update(float deltaTime);
	/// <summary>
	/// ステージの描画
	/// </summary>
	/// <param name="dxCommon"></param>
	void Draw(TKM::DirectXCommon* dxCommon);
	/// <summary>不透明なモデルの描画後に分岐ゲートを重ねます。</summary>
	void DrawChoiceGates(TKM::DirectXCommon* dxCommon);

	struct GateImpact {
		StageRoute::Kind kind;
		Vector3 center;
		Vector3 contact;
	};
	/// <summary>移動中の自機に触れたゲートを一度だけ壊し、演出位置を返します。</summary>
	std::optional<GateImpact> BreakTouchedGate(const Vector3& previousCenter, const Vector3& center, const Vector3& size);
	/// <summary>
	/// ステージにカメラ適用
	/// </summary>
	/// <param name="camera"></param>
	void SetCamera(TKM::Camera* camera);
	/// <summary>
	/// 保存対象となるルート全体の基準オブジェクトを取得する。
	/// </summary>
	TKM::Object3d* GetRoadObject() const { return routeRoot_.get(); }
	/// <summary>分岐口を通過したら、その先の描画区間へ入れ替えます。</summary>
	void AdvanceRoute(const Vector3& position, const Vector3& playerSize);

	/// <summary>
	/// 道路全体が奥のクリップ面に収まる描画距離を取得する。
	/// </summary>
	float GetRequiredFarClip(const TKM::Camera& camera) const;
	/// <summary>
	/// すべての分岐を選んだ先の目的地に到達したか調べます。
	/// </summary>
	bool HasReachedDestination(const Vector3& position) const;
	/// <summary>目的地が出現していれば、奥の壁より先にある感染粒子の中心を返します。</summary>
	std::optional<Vector3> GetDestinationSwarmPosition() const;
	/// <summary>
	/// 山の壁に当たる移動を制限し、接線方向の移動は残す。
	/// </summary>
	Vector3 ResolvePlayerMovement(const Vector3& start, const Vector3& target, const Vector3& playerSize) const;

	/// <summary>地面と山の色。テクスチャはそれぞれの陰影を保持する。</summary>
	Vector3 GetFloorColor() const { return floorColor_; }
	Vector3 GetMountainColor() const { return mountainColor_; }
	void SetFloorColor(const Vector3& color) { floorColor_ = color; }
	void SetMountainColor(const Vector3& color) { mountainColor_ = color; }
	static constexpr Vector3 kDefaultFloorColor{ 1.0f, 0.43f, 0.48f };
	static constexpr Vector3 kDefaultMountainColor{ 1.0f, 0.40f, 0.36f };

#ifdef _DEBUG
	void AddCollisionDebugLines() const;
#endif

#ifdef USE_IMGUI
	void ImGuiDebug();
#endif

private:
	void ResetRoadTransforms();

	void ApplyRoute(bool animate);
	void UpdateChoiceGates();
	std::array<std::unique_ptr<TKM::Object3d>, 2> choiceGates_;
	std::array<bool, 2> showChoiceGates_{};
	std::array<std::optional<StageRoute::Section>, 2> brokenChoiceGates_{};
	enum class RoadAnimation { Hidden, Appearing, Visible, Disappearing };
	struct RoadModels {
		std::unique_ptr<TKM::Object3d> floor;
		std::unique_ptr<TKM::Object3d> folds;
		StageRoute::Section section;
		RoadAnimation animation = RoadAnimation::Hidden;
		float elapsed = 0.0f;
		float exitStartY = 0.0f;
		float exitStartScaleY = 1.0f;
	};
	std::unique_ptr<TKM::Object3d> routeRoot_;
	// 選択時に外れる旧通路と未選択側の2区間を、演出完了まで追加で保持する。
	std::array<RoadModels, StageRoute::kMaxActiveSections + 2> roadModels_;
	StageRoute::Route route_;
	Vector3 floorColor_ = kDefaultFloorColor;
	Vector3 mountainColor_ = kDefaultMountainColor;
};

