#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cmath>

namespace StageRoute {
	enum class Kind { Junction, Left, Right, Destination };

	// 区間ローカル座標。出口と次の入口は同じZ面と道幅を共有する。
	inline constexpr float kJunctionStart = -8.853868f;
	inline constexpr float kJunctionEnd = 8.853868f;
	inline constexpr float kSplit = 4.2f;
	inline constexpr float kTrunkHalfWidth = 3.2f;
	inline constexpr float kOuterExit = 4.355323f;
	inline constexpr float kInnerExit = 1.55f;
	inline constexpr float kExitCenter = (kOuterExit + kInnerExit) * 0.5f;
	inline constexpr float kExitHalfWidth = (kOuterExit - kInnerExit) * 0.5f;
	inline constexpr float kConnectorLength = 6.0f;
	inline constexpr float kConnectorBend = 1.2f;
	inline constexpr float kDestinationLength = 5.5f;
	inline constexpr float kDestinationGoal = 4.4f;
	inline constexpr int kChoiceCount = 5;

	struct Interval {
		float left;
		float right;
	};

	struct CrossSection {
		std::array<Interval, 2> lanes{};
		std::size_t count = 0;
	};

	inline float Smooth(float t) {
		return t * t * (3.0f - 2.0f * t);
	}

	inline float ConnectorExit(Kind kind) {
		return kind == Kind::Left ? -kConnectorBend : kConnectorBend;
	}

	inline CrossSection GetCrossSection(Kind kind, float z) {
		CrossSection result;
		switch (kind) {
		case Kind::Junction: {
			if (z < kJunctionStart || z > kJunctionEnd) { break; }
			const float t = std::clamp((z - 1.0f) / (kJunctionEnd - 1.0f), 0.0f, 1.0f);
			const float outer = std::lerp(kTrunkHalfWidth, kOuterExit, Smooth(t));
			if (z <= kSplit) {
				result.lanes[0] = { -outer, outer };
				result.count = 1;
			} else {
				const float split = (z - kSplit) / (kJunctionEnd - kSplit);
				const float inner = kInnerExit * Smooth(split);
				result.lanes = { Interval{ -outer, -inner }, Interval{ inner, outer } };
				result.count = 2;
			}
			break;
		}
		case Kind::Left:
		case Kind::Right: {
			if (z < 0.0f || z > kConnectorLength) { break; }
			const float t = Smooth(z / kConnectorLength);
			const float center = ConnectorExit(kind) * t;
			const float halfWidth = std::lerp(kExitHalfWidth, kTrunkHalfWidth, t);
			result.lanes[0] = { center - halfWidth, center + halfWidth };
			result.count = 1;
			break;
		}
		case Kind::Destination: {
			if (z < 0.0f || z > kDestinationLength) { break; }
			const float halfWidth = std::lerp(kTrunkHalfWidth, 4.25f, Smooth((std::min)(z / 2.5f, 1.0f)));
			result.lanes[0] = { -halfWidth, halfWidth };
			result.count = 1;
			break;
		}
		}
		return result;
	}

	struct Section {
		Kind kind = Kind::Junction;
		float x = 0.0f;
		float z = 0.0f;
	};

	class Route {
	public:
		Route() { SetJunction(0); }

		const auto& Sections() const { return sections_; }
		std::size_t Count() const { return count_; }
		int Choices() const { return choices_; }

		bool Advance(float x, float z, float halfDepth) {
			if (choices_ == kChoiceCount) { return false; }

			const auto& left = sections_[junctionIndex_ + 1];
			const auto& right = sections_[junctionIndex_ + 2];
			// 分岐面をプレイヤー全体が通過してから前の区間を外す。
			if (z - left.z < halfDepth + 0.20f) { return false; }
			for (const auto* next : { &left, &right }) {
				const auto lanes = GetCrossSection(next->kind, z - next->z);
				if (lanes.count == 0 || x < next->x + lanes.lanes[0].left || x > next->x + lanes.lanes[0].right) {
					continue;
				}
				const Section chosen = *next;
				sections_[0] = chosen;
				++choices_;
				const float nextX = chosen.x + ConnectorExit(chosen.kind);
				const float exitZ = chosen.z + kConnectorLength;
				if (choices_ == kChoiceCount) {
					sections_[1] = { Kind::Destination, nextX, exitZ };
					count_ = 2;
				} else {
					sections_[1] = { Kind::Junction, nextX, exitZ - kJunctionStart };
					SetJunction(1);
				}
				return true;
			}
			return false;
		}

		bool IsAtDestination(float x, float z) const {
			if (choices_ != kChoiceCount) { return false; }
			const auto& destination = sections_[1];
			const auto lanes = GetCrossSection(destination.kind, z - destination.z);
			return z - destination.z >= kDestinationGoal && lanes.count != 0
				&& x >= destination.x + lanes.lanes[0].left && x <= destination.x + lanes.lanes[0].right;
		}

		bool Contains(float x, float z, float halfWidth) const {
			// 区間境界では浮動小数点の丸めで床に隙間を作らない。
			constexpr float tolerance = 0.0001f;
			for (std::size_t i = 0; i < count_; ++i) {
				const auto& section = sections_[i];
				const float begin = section.kind == Kind::Junction ? kJunctionStart : 0.0f;
				const float end = section.kind == Kind::Junction ? kJunctionEnd
					: section.kind == Kind::Destination ? kDestinationLength : kConnectorLength;
				const float localZ = z - section.z;
				if (localZ < begin - tolerance || localZ > end + tolerance) { continue; }
				const auto lanes = GetCrossSection(section.kind, std::clamp(localZ, begin, end));
				for (std::size_t lane = 0; lane < lanes.count; ++lane) {
					const auto& boundary = lanes.lanes[lane];
					if (x - halfWidth >= section.x + boundary.left - tolerance
						&& x + halfWidth <= section.x + boundary.right + tolerance) { return true; }
				}
			}
			return false;
		}

	private:
		void SetJunction(std::size_t index) {
			junctionIndex_ = index;
			const auto junction = sections_[index];
			const float exitZ = junction.z + kJunctionEnd;
			sections_[index + 1] = { Kind::Left, junction.x - kExitCenter, exitZ };
			sections_[index + 2] = { Kind::Right, junction.x + kExitCenter, exitZ };
			count_ = index + 3;
		}

		std::array<Section, 4> sections_{};
		std::size_t count_ = 0;
		std::size_t junctionIndex_ = 0;
		int choices_ = 0;
	};
}
