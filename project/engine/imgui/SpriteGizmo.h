#pragma once
#include "Sprite.h"
#include <span>

namespace TKM {

	//=============================================================
	// SpriteGizmoクラス
	// マウスによるスプライトの移動・拡縮・回転を管理するクラス。
	//=============================================================
	class SpriteGizmo {
	public:
		/// <summary>
		/// マウスがスプライトの表示範囲内にあるか確認します。
		/// </summary>
		bool IsMouseOver(const Sprite* sprite) const;
		bool IsMouseOverHandle(const Sprite* sprite) const;
		void DrawOutline(const Sprite& sprite, unsigned int color, float thickness) const;

		/// <summary>
		/// 選択中スプライトのGizmoの操作を更新します。
		/// 選択中スプライトのGizmoの操作を更新します。
		/// </summary>
		/// <param name="sprite">操作対象のスプライト</param>
		/// <param name="snapTargets">吸着先のスプライト一覧</param>
		/// <param name="canvasSize">吸着先の画面サイズ。省略すると吸着しません。</param>
		void Update(Sprite* sprite, std::span<Sprite* const> snapTargets = {}, Vector2 canvasSize = {});
		void Draw(const Sprite& sprite) const;

		/// <summary>
		/// 回転後のスプライトを画面内に収めます。必要な場合は縦横比を保って縮小します。
		/// </summary>
		void KeepInCanvas(Sprite& sprite, Vector2 canvasSize) const;

		/// <summary>
		/// 操作状態を解除します。
		/// </summary>
		void Clear();

	private:
		enum class Handle {
			None,
			Move,
			TopLeft,
			TopRight,
			BottomRight,
			BottomLeft,
			Rotate,
		};

		struct Geometry {
			Vector2 center_{};
			Vector2 corners_[4]{};
			Vector2 handles_[4]{};
			Vector2 topCenter_{};
			Vector2 rotateHandle_{};
		};

		Geometry CalculateGeometry(const Sprite& sprite) const;
		Handle HitTestHandle(const Geometry& geometry) const;
		void BeginOperation(Sprite* sprite, Handle handle);
		void ApplyOperation(Sprite* sprite, std::span<Sprite* const> snapTargets, Vector2 canvasSize);
		Vector2 SnapPosition(const Sprite& sprite, Vector2 position,
			std::span<Sprite* const> targets, Vector2 canvasSize) const;

		Handle activeHandle_ = Handle::None;
		Sprite* activeSprite_ = nullptr;

		Vector2 startMouse_{};
		Vector2 startPosition_{};
		Vector2 startSize_{};
		Vector2 startCenter_{};
		Vector2 startAnchor_{};
		float startRotation_ = 0.0f;
	};

} // namespace TKM
