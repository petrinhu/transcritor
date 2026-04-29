// src/backend/engine_registry.cpp
#include "backend/EngineRegistry.hpp"
#include <algorithm>
#include <QtGlobal>

void EngineRegistry::registrar(const QString& key, EngineMetadata meta, FactoryFn fn) {
    Q_ASSERT_X(!temEngine(key), "EngineRegistry::registrar",
               qPrintable("Engine '" + key + "' ja registrado"));
    meta.key = key;
    entries_.push_back({std::move(meta), std::move(fn)});
}

std::unique_ptr<IMotorTranscricao> EngineRegistry::criar(const QString& key) {
    auto it = std::find_if(entries_.begin(), entries_.end(),
        [&key](const Entry& e) { return e.meta.key == key; });
    if (it == entries_.end()) return nullptr;
    return it->fn();
}

bool EngineRegistry::temEngine(const QString& key) const {
    return std::any_of(entries_.begin(), entries_.end(),
        [&key](const Entry& e) { return e.meta.key == key; });
}

std::vector<EngineMetadata> EngineRegistry::listarEngines() const {
    std::vector<EngineMetadata> result;
    result.reserve(entries_.size());
    for (const auto& e : entries_)
        result.push_back(e.meta);
    return result;
}
