#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cmath>
#include <random>
#include <optional>
#include <string>
#include "StageDifficulty.h"

namespace StageRoute {
	enum class Kind { Junction, Left, Right, Destination };

	// 区間ローカル座標。出口と次の入口は同じZ面と道幅を共有する。
	inline constexpr float kJunctionStart = -8.853868f;
	inline constexpr float kJunctionEnd = 8.853868f;
	// 既存の floor.obj / folds.obj をY軸で180度回転した後の接続口。
	inline constexpr float kSplit = 4.0f;
	inline constexpr float kTrunkLeft = -2.9634f;
	inline constexpr float kTrunkRight = 2.5548f;
	inline constexpr float kLeftOuter = -3.3971f;
	inline constexpr float kLeftInner = -1.2370f;
	inline constexpr float kRightInner = 1.4520f;
	inline constexpr float kRightOuter = 3.4165f;
	inline constexpr float kLeftExitCenter = (kLeftOuter + kLeftInner) * 0.5f;
	inline constexpr float kRightExitCenter = (kRightInner + kRightOuter) * 0.5f;
	inline constexpr float kConnectorLength = kJunctionEnd - kJunctionStart;
	inline constexpr float kConnectorBend = 1.2f;
	inline constexpr float kDestinationLength = 5.5f;
	inline constexpr float kDestinationGoal = 4.4f;
	inline constexpr int kChoiceCount = 3;
	inline constexpr std::size_t kMaxActiveSections = 5;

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
			// 分岐の山と両脇の山の裾を、既存モデルから測った断面で追う。
			constexpr float samples[][5] = {
				// Z, 左外縁, 左内縁, 右内縁, 右外縁
				{ kJunctionStart, kTrunkLeft, 0.0f, 0.0f, kTrunkRight },
				{ -8.0f, -3.0377f, 0.0f, 0.0f, 2.7414f },
				{ -6.0f, -2.7782f, 0.0f, 0.0f, 2.7350f },
				{ -4.0f, -2.5077f, 0.0f, 0.0f, 2.3281f },
				{ -2.0f, -2.4659f, 0.0f, 0.0f, 2.5441f },
				{  0.0f, -2.1928f, 0.0f, 0.0f, 2.8365f },
				{  2.0f, -2.4463f, 0.0f, 0.0f, 2.9186f },
				{ kSplit, -2.8273f, 0.0f, 0.0f, 3.3985f },
				{  4.5f, -2.8573f, -0.2110f, 0.2530f, 3.2422f },
				{  5.0f, -2.8661f, -0.4942f, 0.5720f, 3.4291f },
				{  6.0f, -3.0029f, -0.7926f, 0.9176f, 3.2943f },
				{  7.0f, -3.2311f, -0.9684f, 1.1295f, 3.2551f },
				{  8.0f, -3.3897f, -1.0122f, 1.2038f, 3.2804f },
				{ kJunctionEnd, kLeftOuter, kLeftInner, kRightInner, kRightOuter },
			};
			std::size_t i = 1;
			while (z > samples[i][0]) { ++i; }
			const auto& from = samples[i - 1];
			const auto& to = samples[i];
			const float t = (z - from[0]) / (to[0] - from[0]);
			const float left = std::lerp(from[1], to[1], t);
			const float right = std::lerp(from[4], to[4], t);
			if (z <= kSplit) {
				result.lanes[0] = { left, right };
				result.count = 1;
			} else {
				result.lanes = { Interval{ left, std::lerp(from[2], to[2], t) },
					Interval{ std::lerp(from[3], to[3], t), right } };
				result.count = 2;
			}
			break;
		}
		case Kind::Left:
		case Kind::Right: {
			if (z < 0.0f || z > kConnectorLength) { break; }
			const float t = Smooth(z / kConnectorLength);
			const float center = ConnectorExit(kind) * t;
			const float entryHalfWidth = kind == Kind::Left
				? (kLeftInner - kLeftOuter) * 0.5f : (kRightOuter - kRightInner) * 0.5f;
			result.lanes[0] = { center + std::lerp(-entryHalfWidth, kTrunkLeft, t),
				center + std::lerp(entryHalfWidth, kTrunkRight, t) };
			result.count = 1;
			break;
		}
		case Kind::Destination: {
			if (z < 0.0f || z > kDestinationLength) { break; }
			const float t = Smooth((std::min)(z / 2.5f, 1.0f));
			result.lanes[0] = { std::lerp(kTrunkLeft, -4.25f, t),
				std::lerp(kTrunkRight, 4.25f, t) };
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
		bool operator==(const Section&) const = default;
	};

	// 初期ステージを根とし、選択履歴に E / H を加えたものが子ステージのID。
	class StageNode {
	public:
		const char* Id() const { return history_.empty() ? "Initial" : history_.c_str(); }
		const std::string& History() const { return history_; }
		int Depth() const { return static_cast<int>(history_.size()); }
		bool IsFinal() const { return Depth() == kChoiceCount; }
		StageDifficulty Difficulty() const {
			if (history_.empty()) { return StageDifficulty::None; }
			return history_.back() == 'E' ? StageDifficulty::Easy : StageDifficulty::Hard;
		}
		std::optional<StageNode> Child(StageDifficulty difficulty) const {
			if (IsFinal() || difficulty == StageDifficulty::None) { return std::nullopt; }
			StageNode child = *this;
			child.history_ += difficulty == StageDifficulty::Easy ? 'E' : 'H';
			return child;
		}

	private:
		std::string history_;
	};

	class Route {
	public:
		Route() { SetJunction(0); }

		const auto& Sections() const { return sections_; }
		std::size_t Count() const { return count_; }
		// 通路に入った時点で移動先のノードに切り替え、到着後も保持する。
		const StageNode& CurrentStage() const { return stage_; }
		int Choices() const { return stage_.Depth(); }
		const std::string& History() const { return stage_.History(); }
		StageDifficulty CurrentDifficulty() const { return stage_.Difficulty(); }
		std::optional<StageNode> NextStage(Kind side) const {
			return stage_.Child(NextDifficulty(side));
		}
		StageDifficulty NextDifficulty(Kind side) const {
			if (stage_.IsFinal() || (side != Kind::Left && side != Kind::Right)) {
				return StageDifficulty::None;
			}
			return side == easySide_ ? StageDifficulty::Easy : StageDifficulty::Hard;
		}
		const Section& CurrentSection() const {
			return sections_[Choices() == 0 || retainingPreviousJunction_ ? 0 : 1];
		}

		bool Advance(float x, float z, float halfDepth) {
			// 選択済みの通路を抜けるまでは、背後のY字も描画・当たり判定に残す。
			if (retainingPreviousJunction_ && z - (sections_[0].z + kConnectorLength) >= halfDepth) {
				retainingPreviousJunction_ = false;
				--count_; // 前のY字は配列の末尾に置いている。
				return true;
			}
			if (retainingPreviousJunction_ || stage_.IsFinal()) { return false; }

			const auto& left = sections_[junctionIndex_ + 1];
			const auto& right = sections_[junctionIndex_ + 2];
			// 分岐面をプレイヤー全体が通過したら、選択を確定する。
			if (z - left.z < halfDepth + 0.20f) { return false; }
			for (const auto* next : { &left, &right }) {
				const auto lanes = GetCrossSection(next->kind, z - next->z);
				if (lanes.count == 0 || x < next->x + lanes.lanes[0].left || x > next->x + lanes.lanes[0].right) {
					continue;
				}
				const Section chosen = *next;
				const auto child = NextStage(chosen.kind);
				if (!child) { return false; }
				const Section previousJunction = sections_[junctionIndex_];
				// ひとつ前に選んだ通路と、今回の未選択側はここで外す。
				sections_[0] = chosen;
				stage_ = *child;
				const float nextX = chosen.x + ConnectorExit(chosen.kind);
				const float exitZ = chosen.z + kConnectorLength;
				if (stage_.IsFinal()) {
					sections_[1] = { Kind::Destination, nextX, exitZ };
					count_ = 2;
				} else {
					sections_[1] = { Kind::Junction, nextX, exitZ - kJunctionStart };
					SetJunction(1);
				}
				sections_[count_++] = previousJunction;
				retainingPreviousJunction_ = true;
				return true;
			}
			return false;
		}

		bool IsAtDestination(float x, float z) const {
			if (!stage_.IsFinal() || retainingPreviousJunction_) { return false; }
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
			// 分岐を作るときだけEasy側を抽選し、反対側は必ずHardにする。
			static thread_local std::mt19937 random{ std::random_device{}() };
			easySide_ = std::bernoulli_distribution{ 0.5 }(random) ? Kind::Left : Kind::Right;
			junctionIndex_ = index;
			const auto junction = sections_[index];
			const float exitZ = junction.z + kJunctionEnd;
			sections_[index + 1] = { Kind::Left, junction.x + kLeftExitCenter, exitZ };
			sections_[index + 2] = { Kind::Right, junction.x + kRightExitCenter, exitZ };
			count_ = index + 3;
		}

		std::array<Section, kMaxActiveSections> sections_{};
		bool retainingPreviousJunction_ = false;
		std::size_t count_ = 0;
		std::size_t junctionIndex_ = 0;
		Kind easySide_ = Kind::Left;
		StageNode stage_;
	};
}
