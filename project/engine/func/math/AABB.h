#pragma once
#undef max
#undef min

#include "MyMath.h"
#include <cmath>
#include <algorithm>

//=============================================================
// AABBクラス
// 軸平行境界ボックス（AABB）の当たり判定を扱うクラス。
//=============================================================
class AABB {
public:
	AABB() = default;
	AABB(const Vector3& center, const Vector3& size)
		: center_(center), halfSize_(size * 0.5f) {
	}

	/// <summary>
	/// AABBの設定
	/// </summary>
	/// <param name="center"></param>
	/// <param name="size"></param>
	void Set(const Vector3& center, const Vector3& size) {
		this->center_ = center;
		this->halfSize_ = size * 0.5f;
	}

	/// <summary>
	/// 点との当たり判定
	/// </summary>
	/// <param name="point"></param>
	/// <returns></returns>
	bool IsCollidingWithPoint(const Vector3& point) const {
		return std::abs(point.x - center_.x) <= halfSize_.x &&
			std::abs(point.y - center_.y) <= halfSize_.y &&
			std::abs(point.z - center_.z) <= halfSize_.z;
	}

	/// <summary>
	/// AABB同士の当たり判定
	/// </summary>
	/// <param name="other"></param>
	/// <returns></returns>
	bool IsCollidingWithAABB(const AABB& other) const {
		return std::abs(center_.x - other.center_.x) <= (halfSize_.x + other.halfSize_.x) &&
			std::abs(center_.y - other.center_.y) <= (halfSize_.y + other.halfSize_.y) &&
			std::abs(center_.z - other.center_.z) <= (halfSize_.z + other.halfSize_.z);
	}

	/// <summary>
	/// 球との当たり判定。箱の最近接点が球の半径内にあれば接触します。
	/// </summary>
	bool IsCollidingWithSphere(const Vector3& center, float radius) const {
		const Vector3 offset = center - center_;
		const Vector3 distance{
			(std::max)(0.0f, std::abs(offset.x) - halfSize_.x),
			(std::max)(0.0f, std::abs(offset.y) - halfSize_.y),
			(std::max)(0.0f, std::abs(offset.z) - halfSize_.z)
		};
		return distance.lengthSquared() <= radius * radius;
	}

	/// <summary>
	/// 線分との当たり判定
	/// </summary>
	/// <param name="s"></param>
	/// <param name="e"></param>
	/// <returns></returns>
	bool IsIntersectSegment(const Vector3& s, const Vector3& e) const {
		Vector3 d = e - s;
		float tmin = 0.0f;
		float tmax = 1.0f;

		auto update = [&](float minB, float maxB, float start, float dir) {
			if (fabsf(dir) < 1e-6f) {
				// 動いてない軸は、スタート位置がボックス内にいなければ即アウト
				return (start >= minB && start <= maxB);
			}
			float t1 = (minB - start) / dir;
			float t2 = (maxB - start) / dir;
			if (t1 > t2) std::swap(t1, t2);
			if (tmin > t2 || tmax < t1) return false;
			tmin = std::max(tmin, t1);
			tmax = std::min(tmax, t2);
			return true;
			};

		// AABB min/max（halfSize を使う）
		float minX = center_.x - halfSize_.x;
		float maxX = center_.x + halfSize_.x;
		float minY = center_.y - halfSize_.y;
		float maxY = center_.y + halfSize_.y;
		float minZ = center_.z - halfSize_.z;
		float maxZ = center_.z + halfSize_.z;

		if (!update(minX, maxX, s.x, d.x)) return false;
		if (!update(minY, maxY, s.y, d.y)) return false;
		if (!update(minZ, maxZ, s.z, d.z)) return false;

		return true;
	}

	/// <summary>
	/// 2つのAABBが、中心と半径を線形に変化させる間に重なるか判定します。
	/// </summary>
	bool IsCollidingDuringMotion(const AABB& end, const AABB& otherStart, const AABB& otherEnd) const {
		const Vector3 startOffset = center_ - otherStart.center_;
		const Vector3 endOffset = end.center_ - otherEnd.center_;
		const Vector3 startExtent = halfSize_ + otherStart.halfSize_;
		const Vector3 endExtent = end.halfSize_ + otherEnd.halfSize_;
		float firstTime = 0.0f;
		float lastTime = 1.0f;

		// 各軸で両側の境界が重なる時刻の範囲を絞る。
		const auto clip = [&](float startGap, float endGap) {
			if (startGap > 0.0f) {
				if (endGap > 0.0f) {
					return false;
				}
				firstTime = (std::max)(firstTime, startGap / (startGap - endGap));
			} else if (endGap > 0.0f) {
				lastTime = (std::min)(lastTime, startGap / (startGap - endGap));
			}
			return firstTime <= lastTime;
		};
		const auto clipAxis = [&](float start, float finish, float startHalf, float endHalf) {
			return clip(start - startHalf, finish - endHalf)
				&& clip(-start - startHalf, -finish - endHalf);
		};
		return clipAxis(startOffset.x, endOffset.x, startExtent.x, endExtent.x)
			&& clipAxis(startOffset.y, endOffset.y, startExtent.y, endExtent.y)
			&& clipAxis(startOffset.z, endOffset.z, startExtent.z, endExtent.z);
	}

private:
	//======================================================================
	// AABB（軸平行境界ボックス）
	//======================================================================
	Vector3 center_{};    // ボックスの中心座標（ワールド）
	Vector3 halfSize_{};  // ボックスの半分のサイズ（各軸方向）
};