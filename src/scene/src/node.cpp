#include "growl/scene/node.h"
#include "glm/ext/matrix_transform.hpp"
#include "growl/core/api/api.h"
#include "growl/core/error.h"
#include "growl/core/graphics/batch.h"
#include "growl/core/graphics/color.h"
#include "growl/core/input/event.h"
#include "growl/core/scripting/script.h"
#include <algorithm>
#include <string>
#ifdef GROWL_IMGUI
#include "glm/ext/scalar_constants.hpp"
#include "growl/imgui/imgui.h"
#include "imgui.h"
#include "imgui_stdlib.h"
#endif

using Growl::API;
using Growl::Batch;
using Growl::Color;
using Growl::Error;
using Growl::InputMouseEvent;
using Growl::Node;
using Growl::Script;

#ifdef GROWL_IMGUI
static const char* debug_rendering_options[]{"Off", "On", "Mouseover"};
static const Color debug_rendering_colors[]{
	{1, 0, 0, .5f}, {0, 1, 0, .5f}, {0, 1, 1, .5f},
	{1, 0, 1, .5f}, {1, 1, 0, .5f},
};
static constexpr int DEBUG_RENDERING_COLORS_COUNT = 5;
#endif

Node::Node(std::string&& label) {
	this->label = std::move(label);
	this->world_transform = glm::identity<glm::mat4x4>();
	this->local_transform = glm::identity<glm::mat4x4>();
}

std::string& Node::getLabel() {
	return label;
}

Node* Node::addChild(std::unique_ptr<Node> node) {
	node->parent = this;
	Node* n = node.get();
	owned_children.emplace(n, std::move(node));
	n->setDepth(depth + 1);
	children.emplace_back(n);
	children_z_order.emplace_back(n);
	z_ordered = false;
	return n;
}

Node* Node::addChild(Node* node) {
	node->parent = this;
	node->setDepth(depth + 1);
	children.emplace_back(node);
	children_z_order.emplace_back(node);
	z_ordered = false;
	return node;
}

void Node::removeChild(int i) {
	children.erase(std::next(children.begin(), i));
	children_z_order.clear();
	for (auto& child : children) {
		children_z_order.emplace_back(child);
	}
	z_ordered = false;
}

void Node::clear() {
	children.clear();
	owned_children.clear();
	children_z_order.clear();
	z_ordered = true;
}

void Node::setDepth(int depth) {
	this->depth = depth;
	for (auto& child : children) {
		child->setDepth(depth + 1);
	}
}

void Node::populateDebugUI(Batch& batch) {
#ifdef GROWL_IMGUI
	Growl::imGuiWindow(
		"Scene",
		[&]() -> void {
			if (ImGui::TreeNodeEx(
					getLabel().c_str(),
					ImGuiTreeNodeFlags_Framed |
						(parent ? 0 : ImGuiTreeNodeFlags_DefaultOpen))) {
				if (ImGui::TreeNodeEx("Node", ImGuiTreeNodeFlags_DefaultOpen)) {
					ImGui::SliderFloat(
						"X", &x, 0.0f,
						parent ? parent->getWidth() : batch.getTargetWidth(),
						"%.2f");
					ImGui::SliderFloat(
						"Y", &y, 0.0f,
						parent ? parent->getHeight() : batch.getTargetHeight(),
						"%.2f");
					ImGui::SliderFloat(
						"Width", &w, 0.0f,
						parent ? parent->getWidth() : batch.getTargetWidth(),
						"%.2f");
					ImGui::SliderFloat(
						"Height", &h, 0.0f,
						parent ? parent->getHeight() : batch.getTargetHeight(),
						"%.2f");
					ImGui::SliderFloat(
						"Rotation", &rotation, 0.0f, 2 * glm::pi<float>(),
						"%.2f");
					int selected_item = (int)debug_rendering;
					if (ImGui::Combo(
							"Debug rendering", &selected_item,
							debug_rendering_options,
							IM_ARRAYSIZE(debug_rendering_options))) {
						setDebugRendering((DebugRendering)selected_item);
					}

					onPopulateDebugUI(batch);
					ImGui::TreePop();
				}

				if (script && ImGui::TreeNode("Script")) {
					ImGui::InputTextMultiline(
						"##source", &(script->getSource()),
						ImVec2(-1, ImGui::GetTextLineHeight() * 16),
						ImGuiInputTextFlags_AllowTabInput);
					if (ImGui::Button("Save")) {
						if (auto err = bindScript(*api, *script)) {
							api->system().log(
								"Node::ImGui", "Failed to rebind script: {}",
								err->message());
						}
					}
					ImGui::TreePop();
				}

				if (!children.empty() && ImGui::TreeNode("Children")) {
					for (auto& child : children) {
						child->populateDebugUI(batch);
					}
					ImGui::TreePop();
				}

				ImGui::TreePop();
			}
		},
		true, ImGuiDockDirection::Left);
#endif
}

void Node::setDebugRendering(DebugRendering debug_rendering) {
	this->debug_rendering = debug_rendering;
	for (auto& child : children) {
		child->setDebugRendering(debug_rendering);
	}
}

void Node::tick(double delta_time) {
	if (!bound_script_obj) {
		return onTick(delta_time);
	}

	std::vector<ScriptingParam> params;
	params.push_back(delta_time);
	if (auto result = api->scripting().executeMethod<void, double>(
			bound_script_obj.get(), "onTick", params);
		!result) {
		api->system().log(
			LogLevel::Warn, "Node::onTick", "Failed to execute method: {}",
			result.error()->message());
	}
}

void Node::onTick(double delta_time) {
	for (auto& child : children) {
		child->tick(delta_time);
	}
}

void Node::draw(Batch& batch, float parent_alpha) {
	if (!isZOrdered()) {
		reorderZ();
	}
	computeLocalTransform();
	if (!parent) {
		populateDebugUI(batch);
	}
	Color c = batch.getColor();
	if (color) {
		batch.setColor(*color);
	}
	onDraw(batch, parent_alpha, world_transform);
#ifdef GROWL_IMGUI
	if (debug_rendering == DebugRendering::ON ||
		(debug_rendering == DebugRendering::MOUSEOVER && debug_mouseover)) {
		batch.setColor(
			debug_rendering_colors[depth % DEBUG_RENDERING_COLORS_COUNT]);
		renderDebug(batch, world_transform);
	}
#endif
	batch.setColor(c);
}

void Node::onDraw(Batch& batch, float parent_alpha, glm::mat4x4 transform) {
	for (auto child : children_z_order) {
		child->draw(batch, parent_alpha);
	}
}

Color Node::getColor() {
	return color ? *color : Color{1.f, 1.f, 1.f};
}

void Node::setClickListener(std::function<bool(float, float)> listener) {
	this->click_listener = std::move(listener);
}

void Node::setZPriority(float z) {
	this->z = z;
	if (this->parent) {
		this->parent->z_ordered = false;
	}
}

bool Node::isDescendantOf(Node* node) {
	if (!node) {
		return false;
	}
	Node* parent = getParent();
	while (parent) {
		if (parent == node) {
			return true;
		}
		parent = parent->getParent();
	}
	return false;
}

void Node::cancelEvent() {
	event_cancelled = true;
	if (parent) {
		parent->cancelEvent();
	}
}

bool Node::onEvent(const InputEvent& event) {
	if (InputProcessor::onEvent(event)) {
		return true;
	}
	bool handled = false;
	this->event_cancelled = false;
	for (auto& child : children) {
		if (!child->shouldReceiveParentEvents()) {
			continue;
		}
		handled |= child->onEvent(event);
		if (this->event_cancelled) {
			break;
		}
	}
	return onPostEvent(event, handled);
}

bool Node::onPostEvent(const InputEvent& event, bool children_handled) {
	return children_handled;
}

glm::vec4 Node::worldToLocalCoordinates(float x, float y) {
	return glm::inverse(world_transform) * glm::vec4(x, y, 0, 1);
}

glm::vec4 Node::localToWorldCoordinates(float x, float y) {
	return world_transform * glm::vec4{x, y, 0, 1};
}

bool Node::hit(float x, float y) {
	glm::vec4 internal_coordinates = worldToLocalCoordinates(x, y);
	return hit(internal_coordinates);
}

bool Node::hit(glm::vec4& internal_coordinates) {
	return !(
		internal_coordinates.x < 0 || internal_coordinates.y < 0 ||
		internal_coordinates.x >= this->w || internal_coordinates.y >= this->h);
}

Error Node::bindScript(API& api, Script& script) {
	this->api = &api;
	this->script = std::make_unique<Script>(script);
	auto res = api.scripting().execute(*this->script);
	if (!res) {
		return std::move(res.error());
	}
	auto obj = std::move(std::get<std::unique_ptr<ScriptingRef>>(*res));
	if (auto err = api.scripting().setField(
			obj.get(), "__ptr", static_cast<void*>(this))) {
		return err;
	}
	if (auto err = api.scripting().setClass(obj.get(), "Node")) {
		return err;
	}
	bound_script_obj = std::move(obj);

	return nullptr;
}

void Node::computeLocalTransform() {
	if (local_transform_dirty) {
		auto translate =
			glm::translate(glm::identity<glm::mat4x4>(), {getX(), getY(), 0});
		auto rotation_origin = glm::translate(
			glm::identity<glm::mat4x4>(), {getWidth() / 2, getHeight() / 2, 0});
		auto rotate =
			glm::rotate(glm::identity<glm::mat4x4>(), getRotation(), {0, 0, 1});
		local_transform = translate * rotation_origin * rotate *
						  glm::inverse(rotation_origin);
	}
	if (world_transform_dirty) {
		if (parent) {
			world_transform = parent->world_transform * local_transform;
		} else {
			world_transform = local_transform;
		}
	}
	local_transform_dirty = false;
	world_transform_dirty = false;
}

void Node::invalidateTransform(bool local) {
	if (local) {
		local_transform_dirty = true;
	}
	world_transform_dirty = true;
	for (auto& child : children) {
		child->invalidateTransform(false);
	}
}

void Node::reorderZ() {
	std::stable_sort(
		children_z_order.begin(), children_z_order.end(),
		[](const Node* a, const Node* b) -> bool { return a->z < b->z; });
	z_ordered = true;
}

bool Node::onMouseEvent(const InputMouseEvent& event) {
	if (!bound_script_obj) {
		return onMouseEventRaw(event);
	}

	std::vector<ScriptingParam> ctor_args;
	ctor_args.push_back(&event);
	auto ctor_result =
		api->scripting().executeConstructor<const InputMouseEvent*>(
			"InputMouseEvent", ctor_args);
	if (!ctor_result) {
		api->system().log(
			LogLevel::Warn, "Node::onMouseEvent",
			"Failed to execute constructor: {}",
			ctor_result.error()->message());
		return false;
	}

	std::vector<ScriptingParam> v;
	v.push_back(std::move(ctor_result.get()));
	auto exec_res =
		api->scripting().executeMethod<bool, std::unique_ptr<ScriptingRef>>(
			bound_script_obj.get(), "onMouseEvent", v);
	if (!exec_res) {
		api->system().log(
			LogLevel::Warn, "Node::onMouseEvent",
			"Failed to execute method: {}", exec_res.error()->message());
		return false;
	}
	return std::get<bool>(*exec_res);
}

bool Node::onMouseEventRaw(const InputMouseEvent& event) {
	if (debug_rendering == DebugRendering::MOUSEOVER) {
		debug_mouseover = hit(event.mouseX, event.mouseY);
	}
	if (click_listener &&
		processClick(event.mouseX, event.mouseY, event.type)) {
		cancelEvent();
		return true;
	}
	return InputProcessor::onMouseEvent(event);
}

bool Node::onKeyboardEvent(const InputKeyboardEvent& event) {
	if (!bound_script_obj) {
		return onKeyboardEventRaw(event);
	}

	std::vector<ScriptingParam> ctor_args;
	ctor_args.push_back(&event);
	auto ctor_result =
		api->scripting().executeConstructor<const InputKeyboardEvent*>(
			"InputKeyboardEvent", ctor_args);
	if (!ctor_result) {
		api->system().log(
			LogLevel::Warn, "Node::onKeyboardEvent",
			"Failed to execute constructor: {}",
			ctor_result.error()->message());
		return false;
	}

	std::vector<ScriptingParam> v;
	v.push_back(std::move(ctor_result.get()));
	auto exec_res =
		api->scripting().executeMethod<bool, std::unique_ptr<ScriptingRef>>(
			bound_script_obj.get(), "onKeyboardEvent", v);
	if (!exec_res) {
		api->system().log(
			LogLevel::Warn, "Node::onKeyboardEvent",
			"Failed to execute method: {}", exec_res.error()->message());
		return false;
	}
	return std::get<bool>(*exec_res);
}

bool Node::onKeyboardEventRaw(const InputKeyboardEvent& event) {
	return InputProcessor::onKeyboardEvent(event);
}

bool Node::onTouchEvent(const InputTouchEvent& event) {
	if (!bound_script_obj) {
		return onTouchEventRaw(event);
	}

	std::vector<ScriptingParam> ctor_args;
	ctor_args.push_back(&event);
	auto ctor_result =
		api->scripting().executeConstructor<const InputTouchEvent*>(
			"InputTouchEvent", ctor_args);
	if (!ctor_result) {
		api->system().log(
			LogLevel::Warn, "Node::onTouchEvent",
			"Failed to execute constructor: {}",
			ctor_result.error()->message());
		return false;
	}

	std::vector<ScriptingParam> v;
	v.push_back(std::move(ctor_result.get()));
	auto exec_res =
		api->scripting().executeMethod<bool, std::unique_ptr<ScriptingRef>>(
			bound_script_obj.get(), "onTouchEvent", v);
	if (!exec_res) {
		api->system().log(
			LogLevel::Warn, "Node::onTouchEvent",
			"Failed to execute method: {}", exec_res.error()->message());
		return false;
	}
	return std::get<bool>(*exec_res);
}

bool Node::onTouchEventRaw(const InputTouchEvent& event) {
	if (click_listener &&
		processClick(event.touchX, event.touchY, event.type)) {
		return true;
	}
	return InputProcessor::onTouchEvent(event);
}

bool Node::onControllerEvent(const InputControllerEvent& event) {
	if (!bound_script_obj) {
		return onControllerEventRaw(event);
	}

	std::vector<ScriptingParam> ctor_args;
	ctor_args.push_back(&event);
	auto ctor_result =
		api->scripting().executeConstructor<const InputControllerEvent*>(
			"InputControllerEvent", ctor_args);
	if (!ctor_result) {
		api->system().log(
			LogLevel::Warn, "Node::onControllerEvent",
			"Failed to execute constructor: {}",
			ctor_result.error()->message());
		return false;
	}

	std::vector<ScriptingParam> v;
	v.push_back(std::move(ctor_result.get()));
	auto exec_res =
		api->scripting().executeMethod<bool, std::unique_ptr<ScriptingRef>>(
			bound_script_obj.get(), "onControllerEvent", v);
	if (!exec_res) {
		api->system().log(
			LogLevel::Warn, "Node::onControllerEvent",
			"Failed to execute method: {}", exec_res.error()->message());
		return false;
	}
	return std::get<bool>(*exec_res);
}

bool Node::onControllerEventRaw(const InputControllerEvent& event) {
	return InputProcessor::onControllerEvent(event);
}

bool Node::processClick(float x, float y, PointerEventType type) {
	bool handled = false;
	auto coords = worldToLocalCoordinates(x, y);
	if (hit(coords)) {
		switch (type) {
		case PointerEventType::Up:
			handled = click_listener_down && click_listener(coords.x, coords.y);
			break;
		case PointerEventType::Down:
			click_listener_down = true;
			click_listener_down_world_x = x;
			click_listener_down_world_y = y;
			handled = true;
			break;
		case PointerEventType::Move:
			if (click_listener_down &&
				!hit(
					click_listener_down_world_x, click_listener_down_world_y)) {
				click_listener_down = false;
			}
		default:
			return false;
		}
	} else if (type == PointerEventType::Move) {
		// Move outside, cancel click
		click_listener_down = false;
	}

	if (type == PointerEventType::Up) {
		click_listener_down = false;
	}
	return handled;
}

#ifdef GROWL_IMGUI
void Node::renderDebug(Batch& batch, glm::mat4x4 transform) {
	batch.drawRect(0, 0, getWidth(), getHeight(), transform, 5.f);
}
#endif
