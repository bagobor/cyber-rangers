#pragma once

// The sector a sortie flies in, seen from above through the rift's camera: a walled
// floor in the owner's colour, dark where the rig has not been, with the subnet's
// servers, the lost packets, the gate and an Iron-Nodes foundry on it.

#include "game/rift_view.h"
#include "sim/sortie.h"
#include "sim/world.h"

namespace cr {

class SortieView {
public:
	explicit SortieView(RiftView& rview) : m_rview(rview) {}

	/// The part of the floor on screen, as far to each side as a rift shows.
	static constexpr glm::vec2 kShown{ 20.f, 12.f };

	/// Puts the camera over the rig; it stops at the sector's edge.
	void frame(const Sortie& s, const fx::Box& vp, const fx::Box& free);
	void build(const World& w, const Sortie& s, glm::vec2 aim, fx::RenderList& list, std::vector<fx::LineVertex>& lines) const;

private:
	void floor(const Sortie& s, glm::vec4 tone, fx::RenderList& list, std::vector<fx::LineVertex>& lines) const;

	RiftView& m_rview;
	glm::vec2 m_centre{ 0.f };	///< what the camera looks at
};

/// The colour a landmark's neon and its dot on the small map are drawn in.
glm::vec4 landmarkColor(const World& w, int server);

} // namespace cr
