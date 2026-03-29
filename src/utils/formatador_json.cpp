#include "utils/formatador_json.hpp"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDateTime>

QString FormatadorJSON::formatar(const std::vector<Segmento>& segmentos, const QString& titulo) {
    QJsonObject root;
    root["titulo"] = titulo.isEmpty() ? "Transcrição Médica" : titulo;
    root["data"] = QDateTime::currentDateTime().toString(Qt::ISODate);
    root["versao_motor"] = "whisper.cpp v1.7.2";

    QJsonArray array;
    for (const auto& s : segmentos) {
        QJsonObject obj;
        obj["timestamp_ms"] = static_cast<qint64>(s.timestampMs);
        obj["falante"] = s.falante;
        obj["texto"] = s.texto;
        array.append(obj);
    }
    root["segmentos"] = array;

    QJsonDocument doc(root);
    return doc.toJson(QJsonDocument::Indented);
}
