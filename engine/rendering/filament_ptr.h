#pragma once

// Private to engine/rendering: owning handles for Filament objects.

#include <filament/Engine.h>
#include <memory>
#include <utility>
#include <utils/Entity.h>
#include <utils/EntityManager.h>

namespace circuit::rendering {

struct FilamentDeleter {
    filament::Engine* engine = nullptr;
    template <typename T> void operator()(T* object) const { engine->destroy(object); }
};

/// Owns an object made by a Filament builder or Engine::create*. The Engine must outlive it.
template <typename T> using FilamentPtr = std::unique_ptr<T, FilamentDeleter>;

template <typename T> FilamentPtr<T> own(filament::Engine& engine, T* object) {
    return FilamentPtr<T>(object, FilamentDeleter{&engine});
}

/// Owns an entity and every Filament component attached to it.
class ScopedEntity {
public:
    explicit ScopedEntity(filament::Engine& engine)
        : engine_(&engine), entity_(utils::EntityManager::get().create()) {}
    ScopedEntity(ScopedEntity&& other) noexcept
        : engine_(other.engine_), entity_(std::exchange(other.entity_, utils::Entity{})) {}
    ScopedEntity& operator=(ScopedEntity&&) = delete;
    ScopedEntity(const ScopedEntity&) = delete;
    ScopedEntity& operator=(const ScopedEntity&) = delete;
    ~ScopedEntity() {
        if (!entity_.isNull()) {
            engine_->destroy(entity_);
            utils::EntityManager::get().destroy(entity_);
        }
    }
    utils::Entity get() const { return entity_; }

private:
    filament::Engine* engine_;
    utils::Entity entity_;
};

} // namespace circuit::rendering
