#pragma once

// How the browser build draws a frame: WebGPU when the browser has it, and
// WebGL 2 when it has no WebGPU or no adapter for it (Linux Chrome and
// Firefox, for now). GameApp asks for one at start and draws through it:
//
//   beginFrame, prepareScene, (gui update), drawScene, (gui render), endFrame
//
// Both give the same picture: ScenePlanner decides what the scene draws, and
// each backend's shaders port the same WGSL.

#include "scene_plan.h"

#include <guilib/guilib.h>

#include <memory>
#include <string>

namespace cr::web {

class Backend {
public:
	virtual ~Backend() = default;

	/// "WebGPU" or "WebGL 2"
	virtual const char* name() const = 0;
	/// The gamegui device that draws into this backend's frames.
	virtual std::shared_ptr<gui::RenderDevice> createGuiDevice(gui::filesystem_ptr fs) = 0;

	/// Starts a frame `width` x `height` device pixels big, cleared to
	/// `clear`; false when there is nothing to draw in this time.
	virtual bool beginFrame(uint32_t width, uint32_t height, glm::vec3 clear) = 0;
	/// Uploads what the scene needs (SceneFrame::width and height are the frame's).
	virtual void prepareScene(const SceneFrame& frame) = 0;
	/// Draws the prepared scene; the GUI draws over it.
	virtual void drawScene() = 0;
	/// Ends the frame and shows it.
	virtual void endFrame() = 0;

	virtual uint32_t width() const = 0;
	virtual uint32_t height() const = 0;
};

/// The WebGPU backend when requestWebGpu() found a device and the canvas
/// takes it, else WebGL 2. Null with `error` when neither works; the page
/// then hears Module.noGraphics().
std::unique_ptr<Backend> createBackend(std::string& error);

} // namespace cr::web
