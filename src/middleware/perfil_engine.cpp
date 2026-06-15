#include "middleware/perfil_engine.hpp"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QStandardPaths>

namespace {

// Fallback embarcado por engine: whisper e faster-whisper têm perfis conhecidos;
// engines desconhecidos herdam o do whisper (conservador). NUNCA falha.
PerfilEngine fallbackEmbarcado(const QString& engineId) {
    if (engineId == QStringLiteral("faster-whisper"))
        return PerfilEngine::fasterWhisperPadrao();
    PerfilEngine p = PerfilEngine::whisperPadrao();
    p.id = engineId; // preserva o id solicitado mesmo no fallback genérico
    return p;
}

// Lê o engines.json da primeira fonte válida (mesma ordem de preferência do
// GerenciadorModelos::carregarCatalogo: override do usuário → dev → resource).
// Self-contained para manter o Middleware independente do Backend.
QJsonObject lerCatalogo() {
    const QStringList fontes = {
        QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) +
            QStringLiteral("/engines.json"),
        QCoreApplication::applicationDirPath() + QStringLiteral("/config/engines.json"),
        QStringLiteral(":/data/engines.json"),
    };
    for (const QString& fonte : fontes) {
        QFile f(fonte);
        if (!f.exists() || !f.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        const QByteArray bruto = f.readAll();
        f.close();
        QJsonParseError perr{};
        const QJsonDocument doc = QJsonDocument::fromJson(bruto, &perr);
        if (perr.error != QJsonParseError::NoError || !doc.isObject())
            continue;
        const QJsonObject root = doc.object();
        if (root.value(QStringLiteral("engines")).isArray())
            return root;
    }
    return {};
}

} // namespace

PerfilEngine PerfilEngine::carregar(const QString& engineId) {
    PerfilEngine perfil = fallbackEmbarcado(engineId);

    const QJsonObject root = lerCatalogo();
    if (root.isEmpty())
        return perfil; // sem catálogo → fallback embarcado (fail-safe)

    const QJsonArray engines = root.value(QStringLiteral("engines")).toArray();
    for (const QJsonValue& v : engines) {
        const QJsonObject eng = v.toObject();
        if (eng.value(QStringLiteral("id")).toString() != engineId)
            continue;

        perfil.id = engineId;
        // Campos ausentes herdam o default do fallback (não zeram o perfil).
        if (eng.contains(QStringLiteral("fatorVram")))
            perfil.fatorVram = eng.value(QStringLiteral("fatorVram")).toDouble(perfil.fatorVram);
        if (eng.contains(QStringLiteral("overheadBaseMb")))
            perfil.overheadBaseMb =
                eng.value(QStringLiteral("overheadBaseMb")).toInt(perfil.overheadBaseMb);
        if (eng.contains(QStringLiteral("overheadPorMbModelo")))
            perfil.overheadPorMbModelo = eng.value(QStringLiteral("overheadPorMbModelo"))
                                             .toDouble(perfil.overheadPorMbModelo);
        // vramMinMB já existe no schema (piso do engine).
        if (eng.contains(QStringLiteral("vramMinMB")))
            perfil.vramMinMb = eng.value(QStringLiteral("vramMinMB")).toInt(perfil.vramMinMb);
        return perfil;
    }

    return perfil; // engine não listado → fallback embarcado
}
