#include "mutt/engine/engine.h"

#include <algorithm>
#include <optional>
#include <ranges>

#include "mutt/basenji/assert.h"
#include "mutt/basset/audio_service.h"
#include "mutt/basset/basset_module.h"
#include "mutt/beagle/log.h"
#include "mutt/bloodhound/bloodhound_module.h"
#include "mutt/boxer/boxer_module.h"
#include "mutt/corgi/corgi_module.h"
#include "mutt/dachshund/dachshund_module.h"
#include "mutt/dalmatian/camera.h"
#include "mutt/dalmatian/dalmatian_module.h"
#include "mutt/dalmatian/rendering_service.h"
#include "mutt/greyhound/greyhound_module.h"
#include "mutt/husky/husky_module.h"
#include "mutt/labrador/save_service.h"
#include "mutt/papillon/papillon_module.h"
#include "mutt/poodle/poodle_module.h"
#include "mutt/engine/window_settings.h"
#include "mutt/vizsla/vizsla_module.h"

namespace mutt {

Result<std::unique_ptr<Engine>> Engine::create(newfoundland::Platform& platform, EngineOptions options) {
    MUTT_ASSERT_MAIN_THREAD();
    std::unique_ptr<Engine> engine(new Engine(platform));
    MUTT_TRY(engine->start(std::move(options)));
    return engine;
}

Result<void> Engine::start(EngineOptions options) {
    project_ = std::move(options.project);
    window_ = options.window;

    if (!options.gpu) {
        nullGpu_ = std::make_unique<dalmatian::NullGpuDevice>();
        options.gpu = nullGpu_.get();
    }
    gpu_ = options.gpu;

    // In dependency order.
    modules_.push_back(std::make_unique<corgi::CorgiModule>());
    modules_.push_back(std::make_unique<greyhound::GreyhoundModule>());
    modules_.push_back(std::make_unique<dalmatian::DalmatianModule>(*options.gpu));
    modules_.push_back(std::make_unique<boxer::BoxerModule>());
    modules_.push_back(std::make_unique<dachshund::DachshundModule>());
    modules_.push_back(std::make_unique<bloodhound::BloodhoundModule>());
    modules_.push_back(std::make_unique<poodle::PoodleModule>());
    modules_.push_back(std::make_unique<vizsla::VizslaModule>(platform_));
    modules_.push_back(std::make_unique<papillon::PapillonModule>(platform_.preferredLanguages()));
    modules_.push_back(std::make_unique<basset::BassetModule>(platform_));
    modules_.push_back(std::make_unique<husky::HuskyModule>(options.scriptTimeLimit));
    for (auto& module : options.modules) {
        modules_.push_back(std::move(module));
    }

    registerWindowSettings(registry_);
    labrador::registerSaveTypes(registry_);
    for (const auto& module : modules_) {
        module->registerTypes(registry_);
    }
    MUTT_TRY(registry_.finish());

    if (options.userFolder.empty()) {
        MUTT_TRY_ASSIGN(options.userFolder, platform_.files().userDataFolder(project_.dataFolderName()));
    }
    jobs_ = std::make_unique<JobSystem>(options.workers);
    assets_ = std::make_unique<labrador::AssetManager>(
        platform_.files(),
        labrador::AssetFolders{project_.folder, std::move(options.userFolder), project_.archive}, jobs_.get());
    for (const auto& module : modules_) {
        module->registerLoaders(*assets_);
    }
    MUTT_TRY(assets_->checkLoaders());

    // The settings of modules can refer to assets.
    MUTT_TRY(assets_->openIndex(options.indexSource));
    MUTT_TRY(configure(project_));
    for (const std::string& name : missingModules()) {
        MUTT_LOG_WARN("engine", "the project needs the module \"{}\", which is not part of this program", name);
    }
    return {};
}

Result<void> Engine::configure(const Project& project) {
    MUTT_TRY(readWindowSettings(project));
    warnOfUnknownWindowSettings(project);
    for (const auto& module : modules_) {
        const std::string_view name = module->projectSection();
        auto result = module->configure(name.empty() ? collie::Value(collie::Object()) : project.section(name));
        if (!result) {
            return std::move(result).error().withContext("could not start the module " + std::string(module->name()));
        }
    }
    return {};
}

Result<void> Engine::setProject(Project project) {
    if (auto result = configure(project); !result) {
        const auto restored = configure(project_);
        MUTT_ASSERT_MSG(restored.ok(), "settings that worked before are refused");
        return result;
    }
    project_ = std::move(project);
    return {};
}

Engine::~Engine() {
    jobs_.reset();
    if (assets_) {
        assets_->collect();
    }
    for (const auto& module : std::views::reverse(modules_)) {
        module->shutdown();
    }
    assets_.reset();
    while (!modules_.empty()) {
        modules_.pop_back();
    }
}

std::vector<std::string> Engine::missingModules() const {
    std::vector<std::string> missing;
    for (const std::string& name : project_.modules) {
        if (std::ranges::none_of(modules_, [&](const auto& module) { return module->name() == name; })) {
            missing.push_back(name);
        }
    }
    return missing;
}

std::unique_ptr<corgi::World> Engine::createWorld(corgi::WorldMode mode) {
    auto world = std::make_unique<corgi::World>(registry_, *assets_, mode);
    world->addService<labrador::SaveService>(platform_.files(), newfoundland::joinPath(assets_->folders().user, "saves"),
                                             project_.saveVersion);
    for (const auto& module : modules_) {
        module->addSystems(*world);
    }
    world->service<basset::AudioService>()->setCamera([&world = *world]() -> std::optional<basset::Ear> {
        const auto* camera = dalmatian::Camera::find(world);
        if (!camera) {
            return std::nullopt;
        }
        const dalmatian::View view = camera->view(world.frameTime().alpha,
                                                  world.service<dalmatian::RenderingService>()->lastLayout());
        return basset::Ear{view.position, view.rotation};
    });
    // Mistakes in the settings are reported when the engine starts.
    const auto settings = readWindowSettings(project_);
    greyhound::WindowOptions options;
    if (settings) {
        options.cursor = settings->cursor;
        options.maxFps = settings->maxFps;
    }
    options.verticalSync = {[this] { return gpu_->verticalSync(); }, [this](bool on) { return gpu_->setVerticalSync(on); }};
    greyhound::addWindow(*world, platform_, window_, std::move(options));
    return world;
}

}  // namespace mutt
