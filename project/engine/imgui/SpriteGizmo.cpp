#define NOMINMAX
#include "SpriteGizmo.h"

#include <algorithm>
#include <array>
#include <cmath>

#ifdef USE_IMGUI
#include "imgui.h"
#include "DebugGameView.h"
#endif

namespace {

	Vector2 RotateVector(const Vector2& value, float rotation) {
		const float cosine = std::cos(rotation);
		const float sine = std::sin(rotation);

		return {
			value.x * cosine - value.y * sine,
			value.x * sine + value.y * cosine
		};
	}

	Vector2 Add(const Vector2& first, const Vector2& second) {
		return { first.x + second.x, first.y + second.y };
	}

	Vector2 Subtract(const Vector2& first, const Vector2& second) {
		return { first.x - second.x, first.y - second.y };
	}

	float DistanceSquared(const Vector2& first, const Vector2& second) {
		const float x = first.x - second.x;
		const float y = first.y - second.y;
		return x * x + y * y;
	}

}

namespace TKM {

	SpriteGizmo::Geometry SpriteGizmo::CalculateGeometry(
		const Sprite& sprite
	) const {
		Geometry geometry{};

		const Vector2& position = sprite.GetPosition();
		const Vector2& size = sprite.GetSize();
		const Vector2& anchor = sprite.GetAnchorPoint();
		const float rotation = sprite.GetRotation();

		const Vector2 centerOffset = {
			(0.5f - anchor.x) * size.x,
			(0.5f - anchor.y) * size.y
		};

		geometry.center_ = Add(
			position,
			RotateVector(centerOffset, rotation)
		);

		const Vector2 halfSize = {
			size.x * 0.5f,
			size.y * 0.5f
		};

		const Vector2 localCorners[4] = {
			{ -halfSize.x, -halfSize.y },
			{ halfSize.x, -halfSize.y },
			{ halfSize.x, halfSize.y },
			{ -halfSize.x, halfSize.y }
		};

		for (int index = 0; index < 4; ++index) {
			geometry.corners_[index] = Add(
				geometry.center_,
				RotateVector(localCorners[index], rotation)
			);
		}

		// 四隅に縦横比を維持した拡縮ハンドルを置く
		geometry.handles_[0] = geometry.corners_[0];
		geometry.handles_[1] = geometry.corners_[1];
		geometry.handles_[2] = geometry.corners_[2];
		geometry.handles_[3] = geometry.corners_[3];

		geometry.topCenter_ = {
			(geometry.corners_[0].x + geometry.corners_[1].x) * 0.5f,
			(geometry.corners_[0].y + geometry.corners_[1].y) * 0.5f
		};

		// 上辺の中央から30px離れた位置へ回転ハンドルを置く
		geometry.rotateHandle_ = Add(
			geometry.topCenter_,
			RotateVector({ 0.0f, -30.0f }, rotation)
		);

		return geometry;
	}

	bool SpriteGizmo::IsMouseOver(const Sprite* sprite) const {
#ifdef USE_IMGUI
		if (!sprite) {
			return false;
		}

		const ImVec2 mouse = DebugGameView::MousePosition();
		const Geometry geometry = CalculateGeometry(*sprite);
		const Vector2 relative = {
			mouse.x - geometry.center_.x,
			mouse.y - geometry.center_.y
		};

		const Vector2 local =
			RotateVector(relative, -sprite->GetRotation());

		const Vector2& size = sprite->GetSize();
		return std::abs(local.x) <= size.x * 0.5f
			&& std::abs(local.y) <= size.y * 0.5f;
#else
		return false;
#endif
	}

	bool SpriteGizmo::IsMouseOverHandle(const Sprite* sprite) const {
#ifdef USE_IMGUI
		return sprite && HitTestHandle(CalculateGeometry(*sprite)) != Handle::None;
#else
		(void)sprite;
		return false;
#endif
	}

	SpriteGizmo::Handle SpriteGizmo::HitTestHandle(
		const Geometry& geometry
	) const {
#ifdef USE_IMGUI
		const ImVec2 mousePosition = DebugGameView::MousePosition();
		const Vector2 mouse = { mousePosition.x, mousePosition.y };
		const float kHitRadius = 10.0f * DebugGameView::GameUnitsPerPixel();
		const float kHitRadiusSquared = kHitRadius * kHitRadius;

		if (DistanceSquared(mouse, geometry.rotateHandle_)
			<= kHitRadiusSquared) {
			return Handle::Rotate;
		}

		const Handle handles[4] = {
			Handle::TopLeft,
			Handle::TopRight,
			Handle::BottomRight,
			Handle::BottomLeft
		};

		for (int index = 0; index < 4; ++index) {
			if (DistanceSquared(mouse, geometry.handles_[index])
				<= kHitRadiusSquared) {
				return handles[index];
			}
		}
#endif

		return Handle::None;
	}

	void SpriteGizmo::BeginOperation(
		Sprite* sprite,
		Handle handle
	) {
#ifdef USE_IMGUI
		const ImVec2 mouse = DebugGameView::MousePosition();
		activeSprite_ = sprite;
		activeHandle_ = handle;
		startMouse_ = { mouse.x, mouse.y };
		startPosition_ = sprite->GetPosition();
		startSize_ = sprite->GetSize();
		startAnchor_ = sprite->GetAnchorPoint();
		startRotation_ = sprite->GetRotation();
		startCenter_ = CalculateGeometry(*sprite).center_;
#endif
	}

	Vector2 SpriteGizmo::SnapPosition(const Sprite& sprite, Vector2 position,
		std::span<Sprite* const> targets, Vector2 canvasSize) const {
#ifdef USE_IMGUI
		struct AxisSnap {
			float threshold;
			float offset = 0.0f;
			float guide = 0.0f;
			bool matched = false;

			void Consider(const std::array<float, 3>& moving, const std::array<float, 3>& fixed) {
				for (float source : moving) {
					for (float target : fixed) {
						const float delta = target - source;
						const float distance = std::abs(delta);
						if (distance < threshold) {
							threshold = distance;
							offset = delta;
							guide = target;
							matched = true;
						}
					}
				}
			}
		};

		// 回転後の四隅から、画面の軸に沿った外接枠の端と中央を求める。
		const auto anchors = [](const Geometry& geometry, float Vector2::*axis, float offset) {
			float low = geometry.corners_[0].*axis;
			float high = low;
			for (const auto& corner : geometry.corners_) {
				low = std::min(low, corner.*axis);
				high = std::max(high, corner.*axis);
			}
			return std::array{ low + offset, (low + high) * 0.5f + offset, high + offset };
		};
		const auto geometry = CalculateGeometry(sprite);
		const Vector2 delta = Subtract(position, sprite.GetPosition());
		const auto movingX = anchors(geometry, &Vector2::x, delta.x);
		const auto movingY = anchors(geometry, &Vector2::y, delta.y);
		// ゲームビューの表示倍率に関係なく画面上の6pxで吸着する。
		const float tolerance = 6.0f * DebugGameView::GameUnitsPerPixel();
		AxisSnap x{ tolerance }, y{ tolerance };
		x.Consider(movingX, { 0.0f, canvasSize.x * 0.5f, canvasSize.x });
		y.Consider(movingY, { 0.0f, canvasSize.y * 0.5f, canvasSize.y });
		for (const auto* target : targets) {
			if (target == &sprite) { continue; }
			const auto targetGeometry = CalculateGeometry(*target);
			x.Consider(movingX, anchors(targetGeometry, &Vector2::x, 0.0f));
			y.Consider(movingY, anchors(targetGeometry, &Vector2::y, 0.0f));
		}

		if (x.matched || y.matched) {
			auto* drawList = DebugGameView::DrawList();
			const auto drawGuide = [drawList](Vector2 start, Vector2 end) {
				start = DebugGameView::ToScreen(start);
				end = DebugGameView::ToScreen(end);
				drawList->AddLine({ start.x, start.y }, { end.x, end.y }, IM_COL32(255, 90, 205, 255), 1.5f);
			};
			DebugGameView::PushClip();
			if (x.matched) { drawGuide({ x.guide, 0.0f }, { x.guide, canvasSize.y }); }
			if (y.matched) { drawGuide({ 0.0f, y.guide }, { canvasSize.x, y.guide }); }
			DebugGameView::PopClip();
		}
		return Add(position, { x.offset, y.offset });
#else
		(void)sprite;
		(void)targets;
		(void)canvasSize;
		return position;
#endif
	}

	void SpriteGizmo::ApplyOperation(Sprite* sprite, std::span<Sprite* const> snapTargets, Vector2 canvasSize) {
#ifdef USE_IMGUI
		const ImVec2 mousePosition = DebugGameView::MousePosition();
		const Vector2 mouse = { mousePosition.x, mousePosition.y };

		if (activeHandle_ == Handle::Move) {
			const Vector2 delta = Subtract(mouse, startMouse_);
			const auto position = Add(startPosition_, delta);
			const bool snap = !ImGui::GetIO().KeyAlt && canvasSize.x > 0 && canvasSize.y > 0
				&& ImGui::IsMouseDragging(ImGuiMouseButton_Left);
			sprite->SetPosition(snap ? SnapPosition(*sprite, position, snapTargets, canvasSize) : position);
			return;
		}

		if (activeHandle_ == Handle::Rotate) {
			const Vector2 direction = Subtract(mouse, startCenter_);
			const float rotation =
				std::atan2(direction.y, direction.x)
				+ 1.57079632679f;
			sprite->SetRotation(rotation);
			return;
		}

		float horizontalDirection = 0.0f;
		float verticalDirection = 0.0f;

		switch (activeHandle_) {
		case Handle::TopLeft:
			horizontalDirection = -1.0f;
			verticalDirection = -1.0f;
			break;
		case Handle::TopRight:
			horizontalDirection = 1.0f;
			verticalDirection = -1.0f;
			break;
		case Handle::BottomRight:
			horizontalDirection = 1.0f;
			verticalDirection = 1.0f;
			break;
		case Handle::BottomLeft:
			horizontalDirection = -1.0f;
			verticalDirection = 1.0f;
			break;
		default:
			return;
		}

		// 反対側の角を固定し、ドラッグ量を対角線へ投影して倍率を求める
		const Vector2 startDiagonal = RotateVector(
			{
				horizontalDirection * startSize_.x,
				verticalDirection * startSize_.y
			},
			startRotation_
		);
		const Vector2 fixedCorner = Subtract(
			startCenter_,
			{
				startDiagonal.x * 0.5f,
				startDiagonal.y * 0.5f
			}
		);
		const Vector2 currentDiagonal = Subtract(mouse, fixedCorner);
		const float diagonalLengthSquared =
			startDiagonal.x * startDiagonal.x
			+ startDiagonal.y * startDiagonal.y;
		const float minimumScale = std::max(
			1.0f / startSize_.x,
			1.0f / startSize_.y
		);
		const float scale = std::max(
			minimumScale,
			(currentDiagonal.x * startDiagonal.x
				+ currentDiagonal.y * startDiagonal.y)
				/ diagonalLengthSquared
		);
		const Vector2 newSize = {
			startSize_.x * scale,
			startSize_.y * scale
		};

		sprite->SetSize(newSize);

		// 拡縮中も反対側の角が動かないように中心位置を更新する
		const Vector2 newCenter = Add(
			fixedCorner,
			{
				startDiagonal.x * scale * 0.5f,
				startDiagonal.y * scale * 0.5f
			}
		);

		// アンカーポイントを考慮して新しい位置を求める
		const Vector2 newCenterOffset = RotateVector(
			{
				(0.5f - startAnchor_.x) * newSize.x,
				(0.5f - startAnchor_.y) * newSize.y
			},
			startRotation_
		);

		sprite->SetPosition(
			Subtract(newCenter, newCenterOffset)
		);
#endif
	}

	void SpriteGizmo::DrawOutline(const Sprite& sprite, unsigned int color, float thickness) const {
#ifdef USE_IMGUI
		auto* drawList = DebugGameView::DrawList();
		if (!drawList) { return; }

		const auto geometry = CalculateGeometry(sprite);
		ImVec2 corners[4];
		for (int i = 0; i < 4; ++i) {
			const auto corner = DebugGameView::ToScreen(geometry.corners_[i]);
			corners[i] = { corner.x, corner.y };
		}
		DebugGameView::PushClip();
		drawList->AddPolyline(corners, 4, color, ImDrawFlags_Closed, thickness);
		DebugGameView::PopClip();
#else
		(void)sprite;
		(void)color;
		(void)thickness;
#endif
	}

	void SpriteGizmo::Draw(const Sprite& sprite) const {
#ifdef USE_IMGUI
		Geometry geometry = CalculateGeometry(sprite);
		ImDrawList* drawList = DebugGameView::DrawList();
		if (!drawList) { return; }
		// ゲーム座標から縮小表示先へ変換し、ゲームビュー内だけに描画する。
		for (auto& corner : geometry.corners_) { corner = DebugGameView::ToScreen(corner); }
		for (auto& handle : geometry.handles_) { handle = DebugGameView::ToScreen(handle); }
		geometry.topCenter_ = DebugGameView::ToScreen(geometry.topCenter_);
		geometry.rotateHandle_ = DebugGameView::ToScreen(geometry.rotateHandle_);
		DebugGameView::PushClip();

		const ImU32 lineColor = IM_COL32(40, 130, 255, 255);
		const ImU32 handleFill = IM_COL32(255, 255, 255, 255);
		const ImU32 handleBorder = IM_COL32(40, 130, 255, 255);

		for (int index = 0; index < 4; ++index) {
			const Vector2& first = geometry.corners_[index];
			const Vector2& second = geometry.corners_[(index + 1) % 4];
			drawList->AddLine(
				{ first.x, first.y },
				{ second.x, second.y },
				lineColor,
				2.0f
			);
		}

		// 上辺と回転ハンドルをつなぐ線
		drawList->AddLine(
			{ geometry.topCenter_.x, geometry.topCenter_.y },
			{ geometry.rotateHandle_.x, geometry.rotateHandle_.y },
			lineColor,
			2.0f
		);

		for (const Vector2& handle : geometry.handles_) {
			drawList->AddCircleFilled(
				{ handle.x, handle.y },
				6.0f,
				handleFill
			);
			drawList->AddCircle(
				{ handle.x, handle.y },
				6.0f,
				handleBorder,
				0,
				2.0f
			);
		}

		drawList->AddCircleFilled(
			{ geometry.rotateHandle_.x, geometry.rotateHandle_.y },
			8.0f,
			handleFill
		);
		drawList->AddCircle(
			{ geometry.rotateHandle_.x, geometry.rotateHandle_.y },
			8.0f,
			handleBorder,
			0,
			2.0f
		);

		// 回転ハンドルの中心へ目印を描く
		drawList->AddText(
			{
				geometry.rotateHandle_.x - 4.0f,
				geometry.rotateHandle_.y - 7.0f
			},
			lineColor,
			"R"
		);
		DebugGameView::PopClip();
#endif
	}

	void SpriteGizmo::Update(Sprite* sprite, std::span<Sprite* const> snapTargets, Vector2 canvasSize) {
#ifdef USE_IMGUI
		if (!sprite || !DebugGameView::DrawList()) {
			Clear();
			return;
		}

		if (activeSprite_ && activeSprite_ != sprite) {
			Clear();
		}

		if (activeHandle_ == Handle::None
			&& ImGui::IsMouseClicked(ImGuiMouseButton_Left)
			&& DebugGameView::CanUseMouse()) {
			const Geometry geometry = CalculateGeometry(*sprite);
			Handle handle = HitTestHandle(geometry);

			if (handle == Handle::None && IsMouseOver(sprite)) {
				handle = Handle::Move;
			}

			if (handle != Handle::None) {
				BeginOperation(sprite, handle);
			}
		}

		if (activeHandle_ != Handle::None) {
			ImGui::SetNextFrameWantCaptureMouse(true);

			if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
				ApplyOperation(sprite, snapTargets, canvasSize);
			} else {
				Clear();
			}
		}
#else
		(void)sprite;
		(void)snapTargets;
		(void)canvasSize;
#endif
	}

	void SpriteGizmo::Clear() {
		activeHandle_ = Handle::None;
		activeSprite_ = nullptr;
	}

} // namespace TKM
