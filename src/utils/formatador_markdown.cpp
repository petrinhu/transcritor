#include "utils/formatador_markdown.hpp"
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDebug>

/**
 * @file formatador_markdown.cpp
 * @brief Implementação do formatador Markdown
 * 
 * Camada: Utils
 * Responsabilidade: Formatar saída em Markdown + JSON
 */

struct FormatadorMarkdown::Impl {
    // Nada por enquanto
};

FormatadorMarkdown::FormatadorMarkdown() 
    : pimpl_(std::make_unique<Impl>()) 
{
}

FormatadorMarkdown::~FormatadorMarkdown() = default;

QString FormatadorMarkdown::formatarSegmento(
    int64_t timestampMs,
    const QString& falante,
    const QString& texto
) {
    // Converte timestamp para HH:MM:SS.mmm
    int64_t ms = timestampMs % 1000;
    int64_t segundos = (timestampMs / 1000) % 60;
    int64_t minutos = (timestampMs / 60000) % 60;
    int64_t horas = timestampMs / 3600000;
    
    QString timestampFormatado = QString("[%1:%2:%3.%4]")
        .arg(horas, 2, 10, QChar('0'))
        .arg(minutos, 2, 10, QChar('0'))
        .arg(segundos, 2, 10, QChar('0'))
        .arg(ms, 3, 10, QChar('0'));
    
    return QString("%1 [%2] %3\n")
        .arg(timestampFormatado, falante, texto);
}

QString FormatadorMarkdown::formatarDocumento(
    const std::vector<std::tuple<int64_t, QString, QString>>& segmentos
) {
    QString documento;
    
    // Cabeçalho
    documento += "# Transcrição Médica\n\n";
    documento += QString("**Data:** %1\n\n").arg(
        QDateTime::currentDateTime().toString("dd/MM/yyyy hh:mm:ss")
    );
    documento += "---\n\n";
    
    // Segmentos
    for (const auto& [timestamp, falante, texto] : segmentos) {
        documento += formatarSegmento(timestamp, falante, texto);
    }
    
    return documento;
}

QString FormatadorMarkdown::gerarJSONSidecar(
    const std::vector<std::tuple<int64_t, QString, QString>>& segmentos,
    const QVariantMap& metadados
) {
    QJsonObject json;
    
    // Metadados
    QJsonObject meta;
    for (auto it = metadados.begin(); it != metadados.end(); ++it) {
        meta[it.key()] = QJsonValue::fromVariant(it.value());
    }
    meta["data"] = QDateTime::currentDateTime().toString(Qt::ISODate);
    json["metadados"] = meta;
    
    // Segmentos
    QJsonArray arraySegmentos;
    for (const auto& [timestamp, falante, texto] : segmentos) {
        QJsonObject segmento;
        segmento["timestamp_ms"] = static_cast<qint64>(timestamp);
        segmento["falante"] = falante;
        segmento["texto"] = texto;
        arraySegmentos.append(segmento);
    }
    json["segmentos"] = arraySegmentos;
    
    QJsonDocument doc(json);
    return doc.toJson(QJsonDocument::Indented);
}
