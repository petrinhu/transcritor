// src/backend/engine_registry.cpp
#include "backend/EngineRegistry.hpp"
#include <QtGlobal>
#include <algorithm>

void EngineRegistry::registrar(const QString& key, EngineMetadata meta, FactoryFn fn) {
    // ID-235: registro pos-freeze e violacao do invariante de imutabilidade.
    // Em debug aborta cedo; em release falha alto e nao muta entries_ (evita
    // data race contra leitores concorrentes de criar()/listarEngines()).
    Q_ASSERT_X(!frozen_, "EngineRegistry::registrar",
               qPrintable("Tentativa de registrar engine '" + key + "' apos freeze()"));
    if (frozen_) {
        qCritical("EngineRegistry::registrar: registry congelado; engine '%s' IGNORADO",
                  qPrintable(key));
        return;
    }
    Q_ASSERT_X(!temEngine(key), "EngineRegistry::registrar",
               qPrintable("Engine '" + key + "' ja registrado"));
    meta.key = key;
    entries_.push_back({std::move(meta), std::move(fn)});
}

void EngineRegistry::freeze() {
    frozen_ = true;
}

std::unique_ptr<IMotorTranscricao> EngineRegistry::criar(const QString& key) {
    // ID-235: criar() antes de freeze() significa que o registro ainda pode
    // mudar — leitura sobre um container potencialmente mutavel. Recusa cedo
    // para forcar o composition root a chamar freeze() ao terminar os registrar().
    Q_ASSERT_X(frozen_, "EngineRegistry::criar",
               qPrintable("criar('" + key + "') chamado antes de freeze()"));
    if (!frozen_) {
        qCritical("EngineRegistry::criar: registry nao congelado; '%s' retornando nullptr",
                  qPrintable(key));
        return nullptr;
    }
    auto it = std::find_if(entries_.begin(), entries_.end(),
                           [&key](const Entry& e) { return e.meta.key == key; });
    if (it == entries_.end())
        return nullptr;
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
