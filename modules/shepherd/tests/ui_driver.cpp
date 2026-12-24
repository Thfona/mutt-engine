#include "ui_driver.h"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <stdexcept>

#include "headless_editor.h"
#include "imgui_internal.h"
#include "mutt/basenji/assert.h"
#include "mutt/engine/engine.h"

namespace mutt::shepherd::test {
namespace {

constexpr dalmatian::PixelSize windowSize{1600, 900};
UiDriver* current = nullptr;

// The text that is visible, or the whole label if there is none.
std::string_view visibleLabel(std::string_view label) {
    const std::string_view visible = label.substr(0, label.find("##"));
    const auto first = visible.find_first_not_of(' ');
    return first == std::string_view::npos ? label : visible.substr(first);
}

}  // namespace

UiDriver::UiDriver(bool withGpu) {
    basenji::setMainThread();
    basenji::setAssertHandler([](const basenji::AssertInfo& info) {
        throw std::logic_error(std::string(info.condition) + " " + std::string(info.message) + " " +
                               std::string(info.file) + ":" + std::to_string(info.line));
    });
    beagle::logger().addSink(log_);
    folder_ = std::filesystem::temp_directory_path() / ("mutt-ui-" + Id64::random().toString());
    std::filesystem::create_directories(folder_ / "user");
    if (withGpu) {
        auto device = dalmatian::createOffscreenGpuDevice();
        if (!device) {
            SKIP("there is no GPU: " << device.error().text());
        }
        gpu_ = std::move(device).value();
        auto gui = ui::SdlGui::create(nullptr, newfoundland::WindowId::None, *gpu_);
        REQUIRE(gui.ok());
        gui_ = std::move(gui).value();
        const auto target = gpu_->createTexture({.size = windowSize, .target = true});
        REQUIRE(target.ok());
        target_ = *target;
    } else {
        gpu_ = std::make_unique<dalmatian::NullGpuDevice>();
        ImGui::CreateContext();
        ui::setUpGui(1.0f);
        ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    }
    ImGui::GetCurrentContext()->TestEngineHookItems = true;
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = {static_cast<float>(windowSize.width), static_cast<float>(windowSize.height)};
    io.DeltaTime = 1.0f / 60.0f;
    current = this;
}

UiDriver::~UiDriver() {
    editor_.reset();
    if (gui_) {
        gpu_->destroyTexture(target_);
        gui_.reset();
    } else if (ImGui::GetCurrentContext()) {
        for (ImTextureData* texture : ImGui::GetPlatformIO().Textures) {
            texture->SetTexID(ImTextureID_Invalid);
            texture->SetStatus(ImTextureStatus_Destroyed);
        }
        ImGui::DestroyContext();
    }
    current = nullptr;
    beagle::logger().removeSink(log_.get());
    basenji::setAssertHandler(nullptr);
    std::error_code ignored;
    std::filesystem::remove_all(folder_, ignored);
}

std::string UiDriver::makeProject(const std::string& name) {
    const std::string project = path(name);
    REQUIRE(createProject(platform_->files(), project, name).ok());
    REQUIRE(platform_->files().writeAtomic(project + "/square.png", std::string_view(whiteSquare())).ok());
    return project;
}

void UiDriver::start(const std::string& project, EditorHost host) {
    ui::EditorOptions options;
    options.userFolder = path("user");
    options.project = project;
    options.host = std::move(host);
    options.textures = [this](dalmatian::TextureId id) {
        return gui_ ? gui_->texture(id) : static_cast<ImTextureID>(static_cast<std::uint32_t>(id));
    };
    editor_ = std::make_unique<ui::Editor>(*platform_, newfoundland::WindowId::None, *gpu_, std::move(options));
    // Panels take a few frames to find their places.
    frames(4);
}

void UiDriver::stop() { editor_.reset(); }

void UiDriver::crash() {
    editor_->keepForRecovery();
    editor_.reset();
}

void UiDriver::frames(int count) {
    for (int i = 0; i < count; ++i) {
        platform_->pumpEvents();
        platform_->advance(1'000'000'000 / 60);
        areas_.clear();
        nextItems_.clear();
        if (gui_) {
            gui_->beginFrame();
        }
        ImGui::NewFrame();
        editor_->update();
        ImGui::Render();
        REQUIRE(gpu_->beginFrame().ok());
        editor_->render();
        if (gui_) {
            const auto drawn = gui_->draw({target_, windowSize, dalmatian::TextureFormat::Rgba8});
            REQUIRE(drawn.ok());
        } else {
            for (ImTextureData* texture : ImGui::GetPlatformIO().Textures) {
                if (texture->Status == ImTextureStatus_WantDestroy) {
                    texture->SetTexID(ImTextureID_Invalid);
                    texture->SetStatus(ImTextureStatus_Destroyed);
                } else if (texture->Status != ImTextureStatus_OK && texture->Status != ImTextureStatus_Destroyed) {
                    texture->SetTexID(ImTextureID{1'000'000});
                    texture->SetStatus(ImTextureStatus_OK);
                }
            }
        }
        REQUIRE(gpu_->endFrame().ok());
        items_.swap(nextItems_);
    }
}

void UiDriver::nameItem(ImGuiID id, const char* label, const char* window) {
    if (const auto area = areas_.find(id); area != areas_.end() && label) {
        nextItems_.push_back({label, window, area->second});
    }
}

const UiDriver::Item* UiDriver::item(std::string_view label, std::string_view window) const {
    for (const Item& item : items_) {
        if ((visibleLabel(item.label) == label || item.label == label) &&
            item.window.find(window) != std::string::npos) {
            return &item;
        }
    }
    return nullptr;
}

bool UiDriver::has(std::string_view label, std::string_view window) const { return item(label, window) != nullptr; }

ImRect UiDriver::areaOf(std::string_view label, std::string_view window) const {
    const Item* found = item(label, window);
    std::string others;
    for (const Item& other : items_) {
        others += "\n    " + other.window + ": " + other.label;
    }
    INFO("control " << label << " in " << window << ", among:" << others);
    REQUIRE(found);
    return found->area;
}

ImVec2 UiDriver::centerOf(std::string_view label, std::string_view window) const {
    return areaOf(label, window).GetCenter();
}

void UiDriver::reveal(std::string_view label, const char* window) {
    const ImGuiWindow* found = ImGui::FindWindowByName(window);
    REQUIRE(found);
    // Low enough to be clicked as a whole.
    const auto visible = [&] { return has(label, window) && found->ClipRect.Contains(areaOf(label, window)); };
    for (int i = 0; i < 50 && !visible(); ++i) {
        moveTo({found->Pos.x + 4.0f, found->Pos.y + found->Size.y * 0.5f});
        wheel(-2);
    }
    REQUIRE(visible());
}

void UiDriver::moveTo(ImVec2 position) {
    ImGui::GetIO().AddMousePosEvent(position.x, position.y);
    frames(2);
}

void UiDriver::button(int button, bool down) {
    ImGui::GetIO().AddMouseButtonEvent(button, down);
    frames(2);
}

void UiDriver::clickAt(ImVec2 position) {
    // Otherwise it would count as a double click.
    ImGui::GetIO().MouseDoubleClickTime = 0.0f;
    moveTo(position);
    button(0, true);
    button(0, false);
}

void UiDriver::click(std::string_view label, std::string_view window) { clickAt(centerOf(label, window)); }

ImVec2 UiDriver::lastCenterOf(std::string_view label, std::string_view window) const {
    const auto last = std::ranges::find_if(items_.rbegin(), items_.rend(), [&](const Item& item) {
        return (visibleLabel(item.label) == label || item.label == label) &&
               item.window.find(window) != std::string::npos;
    });
    INFO("control " << label << " in " << window);
    REQUIRE(last != items_.rend());
    return last->area.GetCenter();
}

void UiDriver::clickLast(std::string_view label, std::string_view window) { clickAt(lastCenterOf(label, window)); }

void UiDriver::clickPage(std::string_view page, const char* panel) {
    ImGuiWindow* window = ImGui::FindWindowByName(panel);
    REQUIRE(window);
    ImGuiTabBar* bar = ImGui::TabBarFindByID(window->GetID("Pages"));
    REQUIRE(bar);
    for (ImGuiTabItem& tab : bar->Tabs) {
        if (page == ImGui::TabBarGetTabName(bar, &tab)) {
            clickAt({bar->BarRect.Min.x + tab.Offset + tab.Width * 0.5f, bar->BarRect.GetCenter().y});
            frames(2);
            return;
        }
    }
    FAIL("there is no page called " << page);
}

void UiDriver::clickTab(const char* panel) {
    const ImGuiWindow* window = ImGui::FindWindowByName(panel);
    REQUIRE(window);
    clickAt(window->DC.DockTabItemRect.GetCenter());
}

void UiDriver::clickPage(const char* page, const char* panel) {
    ImGuiWindow* window = ImGui::FindWindowByName(panel);
    REQUIRE(window);
    ImGuiTabBar* bar = ImGui::GetCurrentContext()->TabBars.GetByKey(window->GetID("Pages"));
    REQUIRE(bar);
    for (ImGuiTabItem& tab : bar->Tabs) {
        if (std::string_view(ImGui::TabBarGetTabName(bar, &tab)) == page) {
            clickAt({bar->BarRect.Min.x + tab.Offset + tab.Width * 0.5f, bar->BarRect.GetCenter().y});
            return;
        }
    }
    FAIL("there is no page " << page << " in " << panel);
}

void UiDriver::doubleClick(std::string_view label, std::string_view window) {
    ImGui::GetIO().MouseDoubleClickTime = 0.3f;
    moveTo(centerOf(label, window));
    for (int i = 0; i < 2; ++i) {
        button(0, true);
        button(0, false);
    }
}

void UiDriver::rightClick(std::string_view label, std::string_view window) {
    moveTo(centerOf(label, window));
    button(1, true);
    button(1, false);
}

void UiDriver::drag(ImVec2 from, ImVec2 to, int button) {
    // Otherwise two in a row would count as a double click.
    ImGui::GetIO().MouseDoubleClickTime = 0.0f;
    moveTo(from);
    this->button(button, true);
    moveTo({from.x + (to.x - from.x) * 0.5f, from.y + (to.y - from.y) * 0.5f});
    moveTo(to);
    this->button(button, false);
}

void UiDriver::wheel(float amount) {
    ImGui::GetIO().AddMouseWheelEvent(0.0f, amount);
    frames(2);
}

void UiDriver::key(ImGuiKeyChord chord) {
    ImGuiIO& io = ImGui::GetIO();
    const auto press = [&](bool down) {
        for (const ImGuiKey modifier : {ImGuiMod_Ctrl, ImGuiMod_Shift, ImGuiMod_Alt}) {
            if (chord & modifier) {
                io.AddKeyEvent(modifier, down);
            }
        }
        io.AddKeyEvent(static_cast<ImGuiKey>(chord & ~ImGuiMod_Mask_), down);
        frames(3);
    };
    press(true);
    press(false);
}

void UiDriver::hold(ImGuiKey key, bool down) {
    ImGui::GetIO().AddKeyEvent(key, down);
    frames(2);
}

void UiDriver::type(std::string_view text) {
    ImGui::GetIO().AddInputCharactersUTF8(std::string(text).c_str());
    frames(3);
}

void UiDriver::fill(std::string_view label, std::string_view text, std::string_view window) {
    click(label, window);
    key(ImGuiMod_Ctrl | ImGuiKey_A);
    type(text);
}

void UiDriver::fillNumber(std::string_view label, int index, std::string_view number, std::string_view window) {
    std::vector<ImVec2> places;
    for (const Item& item : items_) {
        if (item.label == label && item.window.find(window) != std::string::npos) {
            places.push_back(item.area.GetCenter());
        }
    }
    INFO("number " << index << " with the label " << label << " in " << window);
    REQUIRE(static_cast<std::size_t>(index) < places.size());
    ImGui::GetIO().MouseDoubleClickTime = 0.3f;
    moveTo(places[static_cast<std::size_t>(index)]);
    for (int i = 0; i < 2; ++i) {
        button(0, true);
        button(0, false);
    }
    key(ImGuiMod_Ctrl | ImGuiKey_A);
    type(number);
    key(ImGuiKey_Enter);
}

ui::Session& UiDriver::session() {
    REQUIRE(editor_);
    REQUIRE(editor_->session());
    return *editor_->session();
}

corgi::GameObject& UiDriver::find(std::string_view name) {
    corgi::GameObject* object = document().scene().find(name);
    INFO("object " << name);
    REQUIRE(object);
    return *object;
}

dalmatian::Image UiDriver::picture() {
    auto pixels = gpu_->readTexture(target_);
    REQUIRE(pixels.ok());
    return {windowSize, std::move(pixels).value()};
}

}  // namespace mutt::shepherd::test

// Dear ImGui calls these when it is built with IMGUI_ENABLE_TEST_ENGINE.
void ImGuiTestEngineHook_ItemAdd(ImGuiContext*, ImGuiID id, const ImRect& area, const ImGuiLastItemData*) {
    if (mutt::shepherd::test::current && id != 0) {
        mutt::shepherd::test::current->addItem(id, area);
    }
}
void ImGuiTestEngineHook_ItemInfo(ImGuiContext* context, ImGuiID id, const char* label, ImGuiItemStatusFlags) {
    if (mutt::shepherd::test::current) {
        mutt::shepherd::test::current->nameItem(id, label, context->CurrentWindow ? context->CurrentWindow->Name : "");
    }
}
void ImGuiTestEngineHook_Log(ImGuiContext*, const char*, ...) {}
const char* ImGuiTestEngine_FindItemDebugLabel(ImGuiContext*, ImGuiID) { return nullptr; }
