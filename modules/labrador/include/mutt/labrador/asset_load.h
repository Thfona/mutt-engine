#pragma once

#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "mutt/collie/registry.h"

namespace mutt::labrador {

class AssetManager;

// Assets that are loaded in the background. They stay loaded for as long as this exists. If it is dropped earlier, loading
// goes on, and the assets are kept until the next scene change. See docs/specs/labrador.md §4.2.
class AssetLoad final : public collie::Reflected {
public:
    AssetLoad();
    ~AssetLoad() override;
    AssetLoad(const AssetLoad&) = delete;
    AssetLoad& operator=(const AssetLoad&) = delete;

    // From 0 to 1, by bytes. Never goes backwards.
    float progress() const { return progress_; }
    // Everything has been loaded or has failed. Never after cancel, unless it was ready before.
    bool isReady() const { return ready_; }
    const std::vector<std::string>& errors() const { return errors_; }
    // Assets that are not finished are not loaded any more, unless something else needs them.
    void cancel();
    bool isCancelled() const { return cancelled_; }

private:
    friend class AssetManager;
    struct Items;

    std::unique_ptr<Items> items_;
    std::vector<std::string> errors_;
    float progress_ = 0.0f;
    bool ready_ = false;
    bool cancelled_ = false;
};

}  // namespace mutt::labrador
