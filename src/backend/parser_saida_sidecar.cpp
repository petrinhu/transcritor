#include "backend/parser_saida_sidecar.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QMap>

namespace {

constexpr int kVersaoContratoSuportada = 1;

// Mapeia o código de erro do contrato (sidecar/transcritor_sidecar/contrato.py,
// CODIGOS_ERRO) para o ErroSidecar correspondente. Código fora do catálogo
// conhecido vira SaidaInvalida — o contrato pode evoluir; nunca confiar num
// código não catalogado como se fosse um dos nossos.
ErroSidecar mapearCodigoErro(const QString& codigo) {
    static const QMap<QString, ErroSidecar> kMapa = {
        {QStringLiteral("PARAMS_INVALIDOS"), ErroSidecar::ParamsInvalidos},
        {QStringLiteral("WAV_AUSENTE"), ErroSidecar::WavAusente},
        {QStringLiteral("WAV_INVALIDO"), ErroSidecar::WavInvalido},
        {QStringLiteral("MODELO_AUSENTE"), ErroSidecar::ModeloAusente},
        {QStringLiteral("SEM_GPU"), ErroSidecar::SemGpu},
        {QStringLiteral("FALHA_INFERENCIA"), ErroSidecar::FalhaInferencia},
        {QStringLiteral("VERSAO_CONTRATO"), ErroSidecar::VersaoContrato},
    };
    return kMapa.value(codigo, ErroSidecar::SaidaInvalida);
}

// Lê inicio_ms/fim_ms de um objeto de intervalo (palavra/segmento/turno),
// validando presença, não-negatividade e consistência (inicio<=fim<=duração
// total). Retorna false pra qualquer inconsistência — o chamador converte em
// SaidaInvalida. Nunca reporta o VALOR lido no erro (LGPD: campos adjacentes
// podem carregar fala de paciente).
bool lerIntervalo(const QJsonObject& obj, int64_t duracaoTotalMs, int64_t& inicioMs,
                  int64_t& fimMs) {
    if (!obj.contains("inicio_ms") || !obj.contains("fim_ms")) {
        return false;
    }
    inicioMs = static_cast<int64_t>(obj.value("inicio_ms").toDouble(-1));
    fimMs = static_cast<int64_t>(obj.value("fim_ms").toDouble(-1));
    if (inicioMs < 0 || fimMs < 0) {
        return false;
    }
    if (inicioMs > fimMs || fimMs > duracaoTotalMs) {
        return false;
    }
    return true;
}

} // namespace

std::expected<ResultadoSidecar, ErroSidecar> parsearSaidaSidecar(const QByteArray& stdout_json) {
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(stdout_json, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        return std::unexpected(ErroSidecar::SaidaInvalida);
    }
    const QJsonObject raiz = doc.object();

    // Versão primeiro, sempre — payload de outra versão pode nem ter os
    // campos que checamos a seguir (contrato.py::validar segue a mesma ordem).
    if (raiz.value("versao_contrato").toInt(-1) != kVersaoContratoSuportada) {
        return std::unexpected(ErroSidecar::VersaoContrato);
    }

    if (!raiz.contains("ok") || !raiz.value("ok").isBool()) {
        return std::unexpected(ErroSidecar::SaidaInvalida);
    }

    if (!raiz.value("ok").toBool()) {
        const QJsonValue erroVal = raiz.value("erro");
        if (!erroVal.isObject()) {
            return std::unexpected(ErroSidecar::SaidaInvalida);
        }
        const QString codigo = erroVal.toObject().value("codigo").toString();
        if (codigo.isEmpty()) {
            return std::unexpected(ErroSidecar::SaidaInvalida);
        }
        return std::unexpected(mapearCodigoErro(codigo));
    }

    // ok == true (modo "diarize"): campos obrigatórios do contrato §0.3.
    if (!raiz.value("duracao_audio_ms").isDouble()) {
        return std::unexpected(ErroSidecar::SaidaInvalida);
    }
    const int64_t duracaoMs = static_cast<int64_t>(raiz.value("duracao_audio_ms").toDouble());
    if (duracaoMs < 0) {
        return std::unexpected(ErroSidecar::SaidaInvalida);
    }

    if (!raiz.value("palavras").isArray() || !raiz.value("segmentos").isArray() ||
        !raiz.value("turnos_overlap").isArray() || !raiz.value("mapa_falantes").isObject()) {
        return std::unexpected(ErroSidecar::SaidaInvalida);
    }

    ResultadoSidecar resultado;
    resultado.duracao_audio_ms = duracaoMs;

    for (const QJsonValue& v : raiz.value("palavras").toArray()) {
        if (!v.isObject()) {
            return std::unexpected(ErroSidecar::SaidaInvalida);
        }
        const QJsonObject o = v.toObject();
        PalavraFinal p;
        if (!lerIntervalo(o, duracaoMs, p.inicio_ms, p.fim_ms)) {
            return std::unexpected(ErroSidecar::SaidaInvalida);
        }
        if (!o.contains("texto") || !o.contains("falante") || !o.contains("score") ||
            !o.contains("overlap")) {
            return std::unexpected(ErroSidecar::SaidaInvalida);
        }
        p.texto = o.value("texto").toString();
        p.falante = o.value("falante").toString();
        p.score = static_cast<float>(o.value("score").toDouble());
        p.overlap = o.value("overlap").toBool();
        resultado.palavras.push_back(std::move(p));
    }

    for (const QJsonValue& v : raiz.value("segmentos").toArray()) {
        if (!v.isObject()) {
            return std::unexpected(ErroSidecar::SaidaInvalida);
        }
        const QJsonObject o = v.toObject();
        SegmentoFinal s;
        if (!lerIntervalo(o, duracaoMs, s.inicio_ms, s.fim_ms)) {
            return std::unexpected(ErroSidecar::SaidaInvalida);
        }
        if (!o.contains("texto") || !o.contains("falante") || !o.contains("overlap")) {
            return std::unexpected(ErroSidecar::SaidaInvalida);
        }
        s.texto = o.value("texto").toString();
        s.falante = o.value("falante").toString();
        s.overlap = o.value("overlap").toBool();
        resultado.segmentos.push_back(std::move(s));
    }

    for (const QJsonValue& v : raiz.value("turnos_overlap").toArray()) {
        if (!v.isObject()) {
            return std::unexpected(ErroSidecar::SaidaInvalida);
        }
        const QJsonObject o = v.toObject();
        TurnoOverlap t;
        if (!lerIntervalo(o, duracaoMs, t.inicio_ms, t.fim_ms)) {
            return std::unexpected(ErroSidecar::SaidaInvalida);
        }
        if (!o.value("falantes").isArray()) {
            return std::unexpected(ErroSidecar::SaidaInvalida);
        }
        for (const QJsonValue& fv : o.value("falantes").toArray()) {
            if (!fv.isString()) {
                return std::unexpected(ErroSidecar::SaidaInvalida);
            }
            t.falantes << fv.toString();
        }
        resultado.turnosOverlap.push_back(std::move(t));
    }

    const QJsonObject mapaObj = raiz.value("mapa_falantes").toObject();
    for (auto it = mapaObj.constBegin(); it != mapaObj.constEnd(); ++it) {
        if (!it.value().isObject()) {
            return std::unexpected(ErroSidecar::SaidaInvalida);
        }
        const QJsonObject o = it.value().toObject();
        if (!o.contains("rotulo_sugerido") || !o.contains("similaridade_medico")) {
            return std::unexpected(ErroSidecar::SaidaInvalida);
        }
        InfoFalante info;
        info.rotulo_sugerido = o.value("rotulo_sugerido").toString();
        info.similaridade_medico = static_cast<float>(o.value("similaridade_medico").toDouble());
        resultado.mapaFalantes.insert(it.key(), info);
    }

    return resultado;
}

std::expected<PerfilVoz, ErroSidecar> parsearSaidaEnroll(const QByteArray& stdout_json) {
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(stdout_json, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        return std::unexpected(ErroSidecar::SaidaInvalida);
    }
    const QJsonObject raiz = doc.object();

    // Versão primeiro, sempre — mesma ordem de contrato.py::validar e de
    // parsearSaidaSidecar.
    if (raiz.value("versao_contrato").toInt(-1) != kVersaoContratoSuportada) {
        return std::unexpected(ErroSidecar::VersaoContrato);
    }

    if (!raiz.contains("ok") || !raiz.value("ok").isBool()) {
        return std::unexpected(ErroSidecar::SaidaInvalida);
    }

    if (!raiz.value("ok").toBool()) {
        const QJsonValue erroVal = raiz.value("erro");
        if (!erroVal.isObject()) {
            return std::unexpected(ErroSidecar::SaidaInvalida);
        }
        const QString codigo = erroVal.toObject().value("codigo").toString();
        if (codigo.isEmpty()) {
            return std::unexpected(ErroSidecar::SaidaInvalida);
        }
        return std::unexpected(mapearCodigoErro(codigo));
    }

    // ok == true: só é um perfil de voz válido se o modo bater — payload
    // "diarize" com ok:true não tem os campos abaixo, mas checamos o modo
    // explicitamente em vez de confiar na ausência de campo.
    if (raiz.value("modo").toString() != QStringLiteral("enroll")) {
        return std::unexpected(ErroSidecar::SaidaInvalida);
    }

    if (!raiz.value("dim").isDouble()) {
        return std::unexpected(ErroSidecar::SaidaInvalida);
    }
    const int dim = raiz.value("dim").toInt(-1);
    if (dim <= 0) {
        return std::unexpected(ErroSidecar::SaidaInvalida);
    }

    if (!raiz.value("embedding").isArray()) {
        return std::unexpected(ErroSidecar::SaidaInvalida);
    }
    const QJsonArray embeddingArr = raiz.value("embedding").toArray();
    if (embeddingArr.isEmpty() || embeddingArr.size() != dim) {
        return std::unexpected(ErroSidecar::SaidaInvalida);
    }

    PerfilVoz perfil;
    perfil.dim = dim;
    perfil.embedding.reserve(embeddingArr.size());
    for (const QJsonValue& v : embeddingArr) {
        if (!v.isDouble()) {
            return std::unexpected(ErroSidecar::SaidaInvalida);
        }
        perfil.embedding.push_back(static_cast<float>(v.toDouble()));
    }
    perfil.modeloEmbedding = raiz.value("modelo_embedding").toString();

    return perfil;
}
